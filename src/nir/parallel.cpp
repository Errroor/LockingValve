// Запускает одну задачу НИР на нескольких процессах MPI.
// Макрос HEAT_MPI включает в heat.hpp разделение сетки, обмен слоями и совместное вычисление сумм.

#define HEAT_MPI
#include "heat.hpp"

using namespace std;
#ifdef _WIN32
int wmain(int argc, wchar_t **wide) {
    auto strings = heat::utf8_arguments(argc, wide);
    vector<char *> args;
    for (auto &s : strings) {
        args.push_back(s.data());
    }
    args.push_back(nullptr);
    char **argv = args.data();
#else
int main(int argc, char **argv) {
#endif
    MPI_Init(&argc, &argv);
    int result = 0;
    try {
        if (argc==2 && string(argv[1])=="--version") {if (heat::Comm{}.rank==0) heat::print_version();}
        else result = heat::run(heat::parse(argc, argv), heat::Comm{});
    } catch (const exception &e) {
        cerr << "ERROR: " << e.what() << '\n';
        // При ошибке одного процесса остальные могут ждать обмена, поэтому завершаем всю группу.
        MPI_Abort(MPI_COMM_WORLD, 1);
        return 1;
    }
    MPI_Finalize();
    return result;
}
