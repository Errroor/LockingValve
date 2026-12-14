// Запускает расчёт НИР в одном процессе из командной строки.
// Использует то же ядро heat.hpp, что и параллельная версия, и служит эталоном для сравнения.

#include "heat.hpp"

using namespace std;
#ifdef _WIN32
int wmain(int argc, wchar_t **wide) {
    auto strings = heat::utf8_arguments(argc, wide);
    vector<char *> args;
    for (auto &s : strings) {
        args.push_back(s.data());
    }
    char **argv = args.data();
#else
int main(int argc, char **argv) {
#endif
    try {
        if (argc==2 && string(argv[1])=="--version") {heat::print_version();return 0;}
        // Без MPI тот же алгоритм обрабатывает сетку целиком за один запуск.
        return heat::run(heat::parse(argc, argv), heat::Comm{});
    } catch (const exception &e) {
        cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
