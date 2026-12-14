// Хранит журнал решений инженера в текущем сеансе и записывает изменения на диск. Сохраняет
// предыдущую версию при ошибке записи.

#pragma once
#include "lockingvalve/decision.hpp"
#include <QDir>
#include <QSaveFile>
#include <QTemporaryDir>

class DecisionStore final {
    lockingvalve::Json journal_ = lockingvalve::new_decision_journal();
    QString path_, error_;
    std::unique_ptr<QTemporaryDir> directory_;
    // Сначала сохраняем новый журнал, чтобы при ошибке не потерять прежнюю историю.
    void persist(const lockingvalve::Json& document) {
        using namespace std;
        if (path_.isEmpty()) {
            directory_ = make_unique<QTemporaryDir>(QDir::tempPath() + "/LockingValve-decisions-XXXXXX");
            if (!directory_->isValid()) throw runtime_error("Не удалось создать каталог решений");
            path_ = directory_->filePath("decisions.json");
        }
        QSaveFile file(path_); auto payload = QByteArray::fromStdString(document.dump(2));
        if (!file.open(QIODevice::WriteOnly) || file.write(payload) != payload.size() || !file.commit()) throw runtime_error("Не удалось сохранить журнал решений. Имя и выбранный режим оставлены в форме");
        if (directory_) directory_->setAutoRemove(false);
    }
public:
    explicit DecisionStore(QString path = {}) : path_(std::move(path)) {}
    const lockingvalve::Json& document() const { return journal_; }
    const QString& path() const { return path_; }
    const QString& error() const { return error_; }
    bool hasRecords() const { return !journal_.at("events").empty(); }
    const lockingvalve::Json* current() const {
        auto& id = journal_.at("current_decision_id"); if (id.is_null()) return nullptr;
        for (auto& event : journal_.at("events")) if (event.at("kind") == "confirmed" && event.at("record").at("decision_id") == id) return &event.at("record");
        return nullptr;
    }
    const lockingvalve::Json* last() const {
        for (auto it = journal_.at("events").rbegin(); it != journal_.at("events").rend(); ++it) if (it->at("kind") == "confirmed") return &it->at("record");
        return nullptr;
    }
    void confirm(const lockingvalve::Json& record) {
        using namespace std;
        try { auto next = lockingvalve::append_decision(journal_, record); persist(next); journal_ = std::move(next); error_.clear(); }
        catch (const exception& error) { error_ = QString::fromUtf8(error.what()); throw; }
    }
    // При изменении данных отмечаем прежнее решение как утратившее силу.
    void invalidate(const QString& reason, const std::string& at_utc) {
        using namespace std;
        if (!current()) return;
        // Сбрасываем текущее состояние в памяти даже при ошибке записи на диск.
        journal_ = lockingvalve::invalidate_decision(journal_, reason.toStdString(), at_utc);
        try { persist(journal_); error_.clear(); }
        catch (const exception& error) { error_ = QString::fromUtf8(error.what()); }
    }
};
