#pragma once
#include "lockingvalve/solver.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
namespace lockingvalve::solver_io {
inline Json load(const std::filesystem::path& file){
    std::ifstream input(file,std::ios::binary);if(!input)throw std::runtime_error("Cannot open solver request");
    std::string text(8*1024*1024+1,'\0');input.read(text.data(),static_cast<std::streamsize>(text.size()));auto size=input.gcount();if(input.bad()||size>8*1024*1024)throw std::runtime_error("Request read error or request exceeds 8 MiB");text.resize(size);
    std::vector<std::set<std::string>> keys;return Json::parse(text,[&](int,Json::parse_event_t event,Json& parsed){if(event==Json::parse_event_t::object_start)keys.emplace_back();if(event==Json::parse_event_t::key&&!keys.back().insert(parsed.get<std::string>()).second)throw std::runtime_error("Duplicate solver request key");if(event==Json::parse_event_t::object_end)keys.pop_back();return true;});
}
inline void write_result(const Json& json,const std::filesystem::path& file){
    if(std::filesystem::exists(file))throw std::runtime_error("Result file already exists");auto temp=file;temp+=".tmp-"+new_project("temporary").id;
    try{std::ofstream output(temp,std::ios::binary);if(!output)throw std::runtime_error("Cannot create result file");output<<json.dump();output.flush();if(!output)throw std::runtime_error("Result write failed");output.close();if(output.fail())throw std::runtime_error("Result close failed");std::filesystem::rename(temp,file);}catch(...){std::error_code ignored;std::filesystem::remove(temp,ignored);throw;}
}
inline void event(const Json& json){std::cout<<json.dump()<<std::endl;}
}
