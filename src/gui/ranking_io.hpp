// Загружает результаты заданий пакета для сравнения режимов. Сохраняет сведения об ошибках и о
// происхождении каждого результата.

#pragma once
#include "batch_controller.hpp"
#include "lockingvalve/ranking.hpp"
#include <QCryptographicHash>

inline std::vector<lockingvalve::RankingInput> load_ranking_inputs(const std::vector<BatchItem>& items) {
    using namespace std;
    vector<lockingvalve::RankingInput> inputs; qint64 bytes = 0;
    // При загрузке сохраняем порядок заданий, включая завершившиеся с ошибкой.
    for (auto& item : items) {
        lockingvalve::RankingInput input; input.request = item.request; input.state = job_state_name(item.state);
        input.message = item.message.toStdString(); input.mpi = item.mpi; input.processes = item.processes;
        input.result_file = item.resultPath.toStdString();
        if (item.state == JobState::Completed) try {
            QFile file(item.resultPath);
            if (!file.open(QIODevice::ReadOnly) || file.size() > 512ll * 1024 * 1024 || (bytes += file.size()) > 512ll * 1024 * 1024) throw runtime_error("Не удалось прочитать результат в пределах размера пакета");
            auto payload = file.readAll(); input.result_sha256 = QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex().toStdString();
            input.result = lockingvalve::Json::parse(payload.toStdString());
        } catch (const exception& error) { input.message = error.what(); }
        inputs.push_back(std::move(input));
    }
    return inputs;
}
