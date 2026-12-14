// Обеспечивает обмен данными между приложением и обоими решателями. Читает задание, сообщает о
// ходе работы и записывает результат в файл.

#pragma once
#include "lockingvalve/solver.hpp"
#include <filesystem>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
namespace lockingvalve::solver_io {
using namespace std;

inline Json load(const filesystem::path& file){
    ifstream input(file,ios::binary);if(!input)throw runtime_error("Cannot open solver request");
    string text(8*1024*1024+1,'\0');input.read(text.data(),static_cast<streamsize>(text.size()));auto size=input.gcount();if(input.bad()||size>8*1024*1024)throw runtime_error("Request read error or request exceeds 8 MiB");text.resize(size);
    vector<set<string>> keys;return Json::parse(text,[&](int,Json::parse_event_t event,Json& parsed){if(event==Json::parse_event_t::object_start)keys.emplace_back();if(event==Json::parse_event_t::key&&!keys.back().insert(parsed.get<string>()).second)throw runtime_error("Duplicate solver request key");if(event==Json::parse_event_t::object_end)keys.pop_back();return true;});
}
// Сначала завершаем запись во временный файл, затем публикуем готовый результат.
inline void write_result(const Json& json,const filesystem::path& file){
    if(filesystem::exists(file))throw runtime_error("Result file already exists");auto temp=file;temp+=".tmp-"+new_project("temporary").id;
    try{ofstream output(temp,ios::binary);if(!output)throw runtime_error("Cannot create result file");output<<json.dump();output.flush();if(!output)throw runtime_error("Result write failed");output.close();if(output.fail())throw runtime_error("Result close failed");filesystem::rename(temp,file);}catch(...){error_code ignored;filesystem::remove(temp,ignored);throw;}
}
// Только процесс с номером 0 получает собранные поля МКЭ. Окно просмотра можно открыть в ходе расчёта.
// Кадры предварительного просмотра временные. Закрытое окно или занятый файл не должны прерывать расчёт.
// Предварительное поле доступно интерфейсу ещё до завершения расчёта.
inline FrameObserver preview_writer(const filesystem::path& output,const string& id){
    using Clock=chrono::steady_clock;
    return [dir=output.parent_path(),id,next=Clock::time_point{}](const Frame& frame) mutable {
        if(Clock::now()<next)return;
        next=Clock::now()+chrono::milliseconds(100);
        error_code ec;
        if(!filesystem::exists(dir/"watch.flag",ec))return;
        auto path=dir/"preview.json";
        try{
            filesystem::remove(path,ec);
            write_result({{"run_id",id},{"time_s",frame.time_s},{"temperature_c",frame.temperature}},path);
        }catch(const exception&){ /* Повторим попытку при получении следующего кадра. */ }
    };
}
inline void event(const Json& json){cout<<json.dump()<<endl;}
}
