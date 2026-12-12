#pragma once
#include "lockingvalve/decision.hpp"
#include <QDir>
#include <QSaveFile>
#include <QTemporaryDir>

class DecisionStore final {
    lockingvalve::Json journal_ = lockingvalve::new_decision_journal();
    QString path_, error_;
    std::unique_ptr<QTemporaryDir> directory_;
    void persist(const lockingvalve::Json& document) {
        if (path_.isEmpty()) {
            directory_ = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/LockingValve-decisions-XXXXXX");
            if (!directory_->isValid()) throw std::runtime_error("Не удалось создать каталог решений");
            path_ = directory_->filePath("decisions.json");
        }
        QSaveFile file(path_); auto payload = QByteArray::fromStdString(document.dump(2));
        if (!file.open(QIODevice::WriteOnly) || file.write(payload) != payload.size() || !file.commit()) throw std::runtime_error("Не удалось сохранить журнал решений. Имя и выбранный режим оставлены в форме");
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
        try { auto next = lockingvalve::append_decision(journal_, record); persist(next); journal_ = std::move(next); error_.clear(); }
        catch (const std::exception& error) { error_ = QString::fromUtf8(error.what()); throw; }
    }
    void invalidate(const QString& reason, const std::string& at_utc) {
        if (!current()) return;
        // Clear the live state even when the disk is no longer writable.
        journal_ = lockingvalve::invalidate_decision(journal_, reason.toStdString(), at_utc);
        try { persist(journal_); error_.clear(); }
        catch (const std::exception& error) { error_ = QString::fromUtf8(error.what()); }
    }
};
