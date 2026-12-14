// Общее ядро НИР. Собирает систему МКЭ для осесимметричной стенки и на каждом шаге времени решает
// её методом сопряжённых градиентов с предобусловливателем Якоби.
// В режиме MPI процессы делят сетку вдоль оси z и обмениваются температурами соседних слоёв.

#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef HEAT_MPI
#include <mpi.h>
#endif
using namespace std;

#ifndef HEAT_NAMESPACE
#define HEAT_NAMESPACE heat
#endif
namespace HEAT_NAMESPACE {
using Vec = vector<double>;
#ifdef _WIN32
inline vector<string> utf8_arguments(int argc, wchar_t **argv) {
    vector<string> result;
    for (int i = 0; i < argc; ++i) {
        string s;
        for (int j = 0; argv[i][j]; ++j) {
            unsigned v = static_cast<unsigned short>(argv[i][j]);
            if (v >= 0xd800 && v <= 0xdbff) {
                unsigned low = static_cast<unsigned short>(argv[i][++j]);
                if (low < 0xdc00 || low > 0xdfff) {
                    throw runtime_error("Invalid UTF-16");
                }
                v = 0x10000 + ((v - 0xd800) << 10) + (low - 0xdc00);
            } else if (v >= 0xdc00 && v <= 0xdfff) {
                throw runtime_error("Invalid UTF-16");
            }
            if (v < 0x80) {
                s += char(v);
            } else if (v < 0x800) {
                s += char(0xc0 | (v >> 6));
                s += char(0x80 | (v & 63));
            } else if (v < 0x10000) {
                s += char(0xe0 | (v >> 12));
                s += char(0x80 | ((v >> 6) & 63));
                s += char(0x80 | (v & 63));
            } else {
                s += char(0xf0 | (v >> 18));
                s += char(0x80 | ((v >> 12) & 63));
                s += char(0x80 | ((v >> 6) & 63));
                s += char(0x80 | (v & 63));
            }
        }
        result.push_back(s);
    }
    return result;
}
#endif
constexpr double pi = 3.14159265358979323846;
inline void print_version() {
#ifdef __GNUC__
    cout << "GCC " << __VERSION__;
#elif defined(_MSC_VER)
    cout << "MSVC " << _MSC_VER;
#else
    cout << "Compiler: unknown";
#endif
#ifdef _MSVC_LANG
    cout << "; C++ " << _MSVC_LANG << "; NIR FEM revision 2\n";
#else
    cout << "; C++ " << __cplusplus << "; NIR FEM revision 2\n";
#endif
#ifdef HEAT_MPI
    char version[MPI_MAX_LIBRARY_VERSION_STRING];int n=0;
    MPI_Get_library_version(version,&n);cout << string(version,n) << '\n';
#endif
}
inline double now() {
    return chrono::duration<double>(
               chrono::steady_clock::now().time_since_epoch())
        .count();
}
// В последовательном режиме операции обмена не нужны, а локальные суммы уже являются общими.
struct Comm {
    int rank = 0, size = 1;
    Comm() {
#ifdef HEAT_MPI
        MPI_Comm_rank(MPI_COMM_WORLD, &rank);
        MPI_Comm_size(MPI_COMM_WORLD, &size);
#endif
    }
    double reduce(double x, bool maximum = false) const {
#ifdef HEAT_MPI
        double y = 0;
        MPI_Allreduce(&x, &y, 1, MPI_DOUBLE, maximum ? MPI_MAX : MPI_SUM,
                      MPI_COMM_WORLD);
        return y;
#else
        (void)maximum;
        return x;
#endif
    }
    array<double, 5> maxima(array<double, 5> x) const {
#ifdef HEAT_MPI
        array<double, 5> y{};
        MPI_Allreduce(x.data(), y.data(), 5, MPI_DOUBLE, MPI_MAX, MPI_COMM_WORLD);
        return y;
#else
        return x;
#endif
    }
    void barrier() const {
#ifdef HEAT_MPI
        MPI_Barrier(MPI_COMM_WORLD);
#endif
    }
};
// Геометрия ядра задаётся в метрах, время в секундах, температура в градусах Цельсия.
struct Config {
    // nr и nz задают число разбиений по радиусу и высоте, maxit ограничивает число итераций PCG.
    int nr = 16, nz = 24, maxit = 3000;
    bool trace = false;
    // dt задаёт шаг по времени, end задаёт длительность расчёта, tol ограничивает относительную невязку.
    double dt = 10, end = 9000, tol = 1e-12;
    double ri = .1125, ro = .1598, height = .1892, flange = .02365;
    // rho, cp и k задают плотность, удельную теплоёмкость и теплопроводность металла.
    double rho = 7700, cp = 514, k = 45, t0 = 90, alpha = 300;
    double alpha_initial = 8000, target = 450, target_tolerance = 0;
    string test = "heat", profile = "cylinder", scenario = "B", out;
};
// Преобразуем один аргумент командной строки и отклоняем неполные или ошибочные значения.
inline double parse_number(const string &value) {
    size_t used = 0;
    double result = stod(value, &used);
    if (used != value.size() || !isfinite(result)) {
        throw runtime_error("Invalid number");
    }
    return result;
}

inline int parse_integer(const string &value) {
    double result = parse_number(value);
    if (result != floor(result) || result < 0 || result > 100000) {
        throw runtime_error("Invalid integer");
    }
    return int(result);
}

// В трёх исходных сценариях НИР меняется только коэффициент теплоотдачи.
// Множитель сценария применяем один раз к базовому коэффициенту теплоотдачи.
inline double convection_alpha(const Config &c) {
    if (c.scenario == "A") {
        return 2 * c.alpha;
    }
    if (c.scenario == "C") {
        return 0.5 * c.alpha;
    }
    return c.alpha;
}

inline Config parse(int argc, char **argv) {
    Config c;
    for (int i = 1; i < argc; ++i) {
        string key = argv[i];
        if (key == "--trace") {
            c.trace = true;
            continue;
        }
        if (i + 1 == argc) {
            throw runtime_error("Missing option value");
        }
        string v = argv[++i];
        if (key == "--nr") {
            c.nr = parse_integer(v);
        } else if (key == "--nz") {
            c.nz = parse_integer(v);
        } else if (key == "--dt") {
            c.dt = parse_number(v);
        } else if (key == "--end") {
            c.end = parse_number(v);
        } else if (key == "--tol") {
            c.tol = parse_number(v);
        } else if (key == "--maxit") {
            c.maxit = parse_integer(v);
        } else if (key == "--alpha") {
            c.alpha = parse_number(v);
        } else if (key == "--ri") {
            c.ri = parse_number(v);
        } else if (key == "--ro") {
            c.ro = parse_number(v);
        } else if (key == "--height") {
            c.height = parse_number(v);
        } else if (key == "--flange") {
            c.flange = parse_number(v);
        } else if (key == "--rho") {
            c.rho = parse_number(v);
        } else if (key == "--cp") {
            c.cp = parse_number(v);
        } else if (key == "--k") {
            c.k = parse_number(v);
        } else if (key == "--t0") {
            c.t0 = parse_number(v);
        } else if (key == "--alpha-initial") {
            c.alpha_initial = parse_number(v);
        } else if (key == "--target") {
            c.target = parse_number(v);
        } else if (key == "--case") {
            c.test = v;
        } else if (key == "--profile") {
            c.profile = v;
        } else if (key == "--scenario") {
            c.scenario = v;
        } else if (key == "--out") {
            c.out = v;
        } else {
            throw runtime_error("Unknown option: " + key);
        }
    }
    if (c.nr < 2 || c.nz < 2 || c.nr > 2000 || c.nz > 2000 || c.dt <= 0 ||
        c.end <= 0 || c.end > 9000 || c.tol <= 0 || c.tol >= 1 ||
        c.alpha < 0 || c.alpha_initial < 0 || c.maxit < 1 || c.out.empty() ||
        c.ri <= 0 || c.ro <= c.ri || c.height <= 0 || c.flange < 0 ||
        c.rho <= 0 || c.cp <= 0 || c.k <= 0 || c.t0 < -273.15 ||
        c.target < -273.15 || !isfinite(2*c.alpha)) {
        throw runtime_error("Invalid configuration");
    }
    if (c.test != "heat" && c.test != "mms") {
        throw runtime_error("case: heat or mms");
    }
    if (c.profile != "cylinder" && c.profile != "flange") {
        throw runtime_error("profile: cylinder or flange");
    }
    if (c.scenario != "A" && c.scenario != "B" && c.scenario != "C") {
        throw runtime_error("scenario: A, B or C");
    }
    if (c.profile=="flange" && (c.nz<3 || c.flange/(c.ro-c.ri)*c.nr>2000)) throw runtime_error("Flange requires nz >= 3 and at most 2000 extension cells");
    if (c.test == "mms") {
        if (c.profile != "cylinder") {
            throw runtime_error("MMS requires cylinder");
        }
        // Для теста с заданным точным решением используем опубликованный набор параметров, независимый от настроек прогрева.
        c.ri = .10; c.ro = .16; c.height = .18; c.rho = 7800;
        c.cp = 500;
        c.k = 35;
        c.t0 = 20;
    }
    return c;
}
// Температура насыщения по IAPWS-IF97, область 4, уравнение 31. Давление задано в МПа.
// Температура насыщения на начальном участке зависит от давления пара.
inline double saturation(double p) {
    const double n[] = {0,
                        1167.0521452767,
                        -724213.16703206,
                        -17.073846940092,
                        12020.82470247,
                        -3232555.0322333,
                        14.91510861353,
                        -4823.2657361591,
                        405113.40542057,
                        -.23855557567849,
                        650.17534844798};
    double b = pow(p, .25), e = b * b + n[3] * b + n[6];
    double f = n[1] * b * b + n[4] * b + n[7];
    double g = n[2] * b * b + n[5] * b + n[8];
    double d = 2 * g / (-f - sqrt(f * f - 4 * e * g));
    return (n[10] + d - sqrt(pow(n[10] + d, 2) - 4 * (n[9] + n[10] * d))) /
               2 -
           273.15;
}
inline array<double, 2> steam(double t) {
    const double times[] = {0, 900, 1800, 2700, 4500, 6300, 9000};
    const double pres[] = {.2, 1, 2, 2, 4, 6, 7.3};
    const double temp[] = {
        saturation(.2), saturation(1), saturation(2), 250, 350, 430, 497};
    int a = 0;
    while (a < 5 && t > times[a + 1]) {
        ++a;
    }
    double s = (t - times[a]) / (times[a + 1] - times[a]);
    double p = pres[a] + s * (pres[a + 1] - pres[a]);
    double ts =
        t <= 1800 ? saturation(p) : temp[a] + s * (temp[a + 1] - temp[a]);
    return {p, ts};
}
struct Point {
    double r, z;
};
// Наружный выступ учебной модели имеет прямоугольное сечение. Узлы сетки совпадают с его границами по оси.
// На ортогональной сетке получаются прямоугольные треугольники P1 и неположительные внедиагональные
// элементы матрицы жёсткости. Это позволяет обойтись без искусственной диффузии на скошенных элементах.
// Дополнительные ячейки продолжают стенку по радиусу только в зоне выступа.
inline int extra_cells(const Config& c) {
    return c.profile=="flange" && c.flange>0 ? max(1,int(ceil(c.nr*c.flange/(c.ro-c.ri)))) : 0;
}
inline int grid_width(const Config& c){return c.nr+1+extra_cells(c);}
inline int band_begin(const Config& c){return max(1,int(round(.35*c.nz)));}
inline int band_end(const Config& c){return min(c.nz-1,max(band_begin(c)+1,int(round(.65*c.nz))));}
inline int radial_cells(int j,const Config& c){return c.nr+(j>=band_begin(c)&&j<band_end(c)?extra_cells(c):0);}
inline bool active_node(int id,const Config& c){int w=grid_width(c),i=id%w,j=id/w;return i<=c.nr||(j>=band_begin(c)&&j<=band_end(c));}
inline double z_coordinate(int j,const Config& c){
    if(!extra_cells(c))return c.height*j/c.nz;
    int a=band_begin(c),b=band_end(c);
    if(j<=a)return .35*c.height*j/a;
    if(j<=b)return c.height*(.35+.30*(j-a)/(b-a));
    return c.height*(.65+.35*(j-b)/(c.nz-b));
}
inline Point point(int id,const Config& c){
    int w=grid_width(c),i=id%w,j=id/w;
    double r=i<=c.nr?c.ri+(c.ro-c.ri)*i/c.nr:c.ro+c.flange*(i-c.nr)/extra_cells(c);
    return {r,z_coordinate(j,c)};
}
inline int physical_nodes(const Config& c){return (c.nr+1)*(c.nz+1)+extra_cells(c)*(band_end(c)-band_begin(c)+1);}
inline int physical_triangles(const Config& c){return 2*(c.nr*c.nz+extra_cells(c)*(band_end(c)-band_begin(c)));}
inline bool boundary(int id, const Config &c) {
    int i = id % (c.nr + 1), j = id / (c.nr + 1);
    return i == 0 || i == c.nr || j == 0 || j == c.nz;
}
// В задаче MMS известное решение служит эталоном при проверке сходимости.
inline array<double, 2> exact(Point p, double t, const Config &c) {
    double h = c.ro - c.ri, g = 4 * (p.r - c.ri) * (c.ro - p.r) / (h * h);
    double gr = 4 * (c.ro + c.ri - 2 * p.r) / (h * h), grr = -8 / (h * h);
    double v = 100 * exp(-t / 300) * sin(pi * p.z / c.height);
    double theta = v * g,
           lap = v * (grr + gr / p.r - pow(pi / c.height, 2) * g);
    return {theta, -c.rho * c.cp * theta / 300 - c.k * lap};
}
constexpr double bary[7][3] = {
    {1. / 3, 1. / 3, 1. / 3},
    {.059715871789770, .470142064105115, .470142064105115},
    {.470142064105115, .059715871789770, .470142064105115},
    {.470142064105115, .470142064105115, .059715871789770},
    {.797426985353087, .101286507323456, .101286507323456},
    {.101286507323456, .797426985353087, .101286507323456},
    {.101286507323456, .101286507323456, .797426985353087}};
constexpr double qw[7] = {.225,
                          .132394152788506,
                          .132394152788506,
                          .132394152788506,
                          .125939180544827,
                          .125939180544827,
                          .125939180544827};
// Каждый процесс хранит свою полосу сетки. Номера узлов всей задачи остаются общими.
struct Domain {
    const Config &c;
    const Comm &comm;
    int width, begin, end, first, count;
    vector<bool> active;
    Domain(const Config &cfg, const Comm &world) : c(cfg), comm(world) {
        width = grid_width(c);
        int rows = c.nz + 1;
        if (comm.size > rows) {
            throw runtime_error("Too many processes for axial rows");
        }
        begin = comm.rank * (rows / comm.size) +
                min(comm.rank, rows % comm.size);
        end = begin + rows / comm.size + (comm.rank < rows % comm.size);
        first = begin * width;
        count = (end - begin) * width;
        active.resize(count);for(int i=0;i<count;++i)active[i]=active_node(i+first,c);
    }
    Vec halo(const Vec &x) const {
        Vec y(count + 2 * width, 0);
        copy(x.begin(), x.end(), y.begin() + width);
#ifdef HEAT_MPI
        // На торцах области MPI_PROC_NULL заменяет отсутствующего соседа.
        int left = comm.rank ? comm.rank - 1 : MPI_PROC_NULL;
        int right =
            comm.rank + 1 < comm.size ? comm.rank + 1 : MPI_PROC_NULL;
        MPI_Sendrecv(x.data(), width, MPI_DOUBLE, left, 10,
                     y.data() + width + count, width, MPI_DOUBLE, right, 10,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        MPI_Sendrecv(x.data() + count - width, width, MPI_DOUBLE, right, 11,
                     y.data(), width, MPI_DOUBLE, left, 11, MPI_COMM_WORLD,
                     MPI_STATUS_IGNORE);
#endif
        return y;
    }
    double value(const Vec &h, int global) const {
        return h.at(global - first + width);
    }
    Vec gather(const Vec &x) const {
        Vec result(comm.rank == 0 ? (c.nz + 1) * width : 0);
#ifdef HEAT_MPI
        vector<int> counts(comm.size), offsets(comm.size);
        for (int r = 0; r < comm.size; ++r) {
            counts[r] =
                ((c.nz + 1) / comm.size + (r < (c.nz + 1) % comm.size)) *
                width;
            offsets[r] = (r * ((c.nz + 1) / comm.size) +
                          min(r, (c.nz + 1) % comm.size)) *
                         width;
        }
        MPI_Gatherv(x.data(), count, MPI_DOUBLE, result.data(),
                    counts.data(), offsets.data(), MPI_DOUBLE, 0,
                    MPI_COMM_WORLD);
#else
        result = x;
#endif
        return result;
    }
};
struct Entry {
    double m = 0, k = 0, b = 0;
};
// При сборке учитываем вклад каждого треугольника в строки его вершин.
struct Matrix {
    const Domain &d;
    // В разреженной матрице row задаёт границы строк, col хранит номера столбцов.
    vector<int> row, col;
    Vec m, k, b, load, edge, lumped_mass;

    Matrix(const Domain &domain)
        : d(domain), load(d.count, 0), edge(d.count, 0) {
        // По координатам трёх вершин вычисляем вклад одного линейного элемента P1.
        vector<map<int, Entry>> rows(d.count);
        auto tri = [&](array<int, 3> ids) {
            Point p[3];
            for (int i = 0; i < 3; ++i) {
                p[i] = point(ids[i], d.c);
            }
            double det = (p[1].r - p[0].r) * (p[2].z - p[0].z) -
                         (p[2].r - p[0].r) * (p[1].z - p[0].z);
            if (det <= 0) {
                throw runtime_error("Invalid element orientation");
            }
            double grad[3][2] = {
                {(p[1].z - p[2].z) / det, (p[2].r - p[1].r) / det},
                {(p[2].z - p[0].z) / det, (p[0].r - p[2].r) / det},
                {(p[0].z - p[1].z) / det, (p[1].r - p[0].r) / det}};
            for (int q = 0; q < 7; ++q) {
                Point x{0, 0};
                for (int a = 0; a < 3; ++a) {
                    x.r += bary[q][a] * p[a].r;
                    x.z += bary[q][a] * p[a].z;
                }
                double w = pi * det * qw[q] * x.r;
                for (int a = 0; a < 3; ++a) {
                    int r = ids[a] - d.first;
                    if (r < 0 || r >= d.count) {
                        continue;
                    }
                    if (d.c.test == "mms") {
                        load[r] += w * bary[q][a] * exact(x, 0, d.c)[1];
                    }
                    for (int b0 = 0; b0 < 3; ++b0) {
                        auto &e = rows[r][ids[b0]];
                        e.m +=
                            w * d.c.rho * d.c.cp * bary[q][a] * bary[q][b0];
                        e.k += w * d.c.k *
                               (grad[a][0] * grad[b0][0] +
                                grad[a][1] * grad[b0][1]);
                    }
                // Добавляем прилегающий ряд элементов, чтобы учесть вклад по обе стороны границы процессов.
                }
            }
        };
        for (int j = max(0, d.begin - 1); j < min(d.c.nz, d.end); ++j) {
            for (int i = 0; i < radial_cells(j,d.c); ++i) {
                int a = j * d.width + i, b0 = a + 1, cc = a + d.width,
                    dd = cc + 1;
                tri({a, b0, dd});
                // Внутренняя грань при вращении образует полосу цилиндра площадью 2πrΔz.
                tri({a, dd, cc});
            }
        }
        for (int j = max(0, d.begin - 1); j < min(d.c.nz, d.end); ++j) {
            int ids[2] = {j * d.width, (j + 1) * d.width};
            double area = 2 * pi * d.c.ri * (z_coordinate(j+1,d.c)-z_coordinate(j,d.c));
            for (int a = 0; a < 2; ++a) {
                int r = ids[a] - d.first;
                if (r < 0 || r >= d.count) {
                    continue;
                }
                edge[r] += area / 2;
                for (int b0 = 0; b0 < 2; ++b0) {
                    rows[r][ids[b0]].b +=
                        area * (a == b0 ? 1. / 3 : 1. / 6);
                }
            }
        }
        // Перенос сумм строк на диагональ сохраняет полную теплоёмкость и входящий тепловой поток.
        // Для прямоугольных треугольников K_ij ≤ 0 при i ≠ j. Добавочная диффузия вдоль рёбер не нужна.
        lumped_mass.resize(d.count);
        for(int i=0;i<d.count;++i){
            int gi=i+d.first;double capacity=0,robin=0;
            for(auto &[j,e]:rows[i]){capacity+=e.m;robin+=e.b;e.m=e.b=0;
                if(j!=gi&&e.k>1e-10)throw runtime_error("Non-monotone stiffness: invalid mesh");}
            auto &diagonal=rows[i][gi];diagonal.m=lumped_mass[i]=capacity;diagonal.b=robin;
        }
        row.push_back(0);
        for (int i = 0; i < d.count; ++i) {
            bool fixed = !d.active[i] || (d.c.test == "mms" && boundary(i + d.first, d.c));
            for (auto item : rows[i]) {
                bool fixedcol =
                    d.c.test == "mms" && boundary(item.first, d.c);
                Entry e = item.second;
                if (fixed || fixedcol) {
                    e = {};
                }
                col.push_back(item.first);
                m.push_back(e.m);
                k.push_back(e.k);
                b.push_back(e.b);
            }
            if (fixed) {
                load[i] = edge[i] = lumped_mass[i] = 0;
            }
            row.push_back(int(col.size()));
        }
    }
    Vec multiply(const Vec &x, double dt, double alpha,
                 bool mass = false) const {
        Vec y(d.count, 0);
        if (mass) {
            for (int i = 0; i < d.count; ++i) y[i] = lumped_mass[i] * x[i];
            return y;
        }
        Vec h = d.halo(x);
        for (int i = 0; i < d.count; ++i) {
            if (!d.active[i] || (d.c.test == "mms" && boundary(i + d.first, d.c))) {
                y[i] = x[i];
                continue;
            }
            for (int j = row[i]; j < row[i + 1]; ++j) {
                y[i] += (mass ? m[j] : m[j] / dt + k[j] + alpha * b[j]) *
                        d.value(h, col[j]);
            }
        }
        return y;
    }
    Vec diagonal(double dt, double alpha) const {
        Vec y(d.count, 1);
        for (int i = 0; i < d.count; ++i) {
            if (!d.active[i] || (d.c.test == "mms" && boundary(i + d.first, d.c))) {
                continue;
            }
            for (int j = row[i]; j < row[i + 1]; ++j) {
                if (col[j] == i + d.first) {
                    y[i] = m[j] / dt + k[j] + alpha * b[j];
                }
            }
            if (y[i] <= 0) {
                throw runtime_error("Nonpositive diagonal");
            }
        }
        return y;
    }
};
// Скалярное произведение требует суммирования вкладов всех процессов.
inline double dot(const Vec &a, const Vec &b, const Comm &c) {
    double v = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        v += a[i] * b[i];
    }
    return c.reduce(v);
}
struct SolveInfo {
    int iterations;
    double residual;
};
inline SolveInfo pcg(const Matrix &a, const Vec &rhs, Vec &x, double dt,
                     double alpha) {
    const Comm &comm = a.d.comm;
    const Config &c = a.d.c;
    Vec ax = a.multiply(x, dt, alpha), r(x.size()), z(x.size()),
        p(x.size());
    const Vec diag = a.diagonal(dt, alpha);
    // Оба скалярных произведения используют одну невязку. Суммируем их по всем процессам за одну коллективную операцию.
    // Предобусловливатель Якоби масштабирует невязку по диагонали системы.
    auto precondition = [&] {
        array<double,2> sums{};
        for (size_t i=0;i<r.size();++i) {
            z[i]=r[i]/diag[i];
            sums[0]+=r[i]*r[i];
            sums[1]+=r[i]*z[i];
        }
#ifdef HEAT_MPI
        MPI_Allreduce(MPI_IN_PLACE,sums.data(),2,MPI_DOUBLE,MPI_SUM,MPI_COMM_WORLD);
#endif
        return sums;
    };
    // Начальное приближение берём из текущего вектора температурных приращений.
    for (size_t i=0;i<x.size();++i) r[i]=rhs[i]-ax[i];
    const double scale = max(1., sqrt(dot(rhs, rhs, comm)));
    auto products=precondition();
    p=z;
    double residual=sqrt(products[0])/scale, rz=products[1];
    if (residual <= c.tol) {
        return {0, residual};
    }
    for (int it = 1; it <= c.maxit; ++it) {
        Vec ap = a.multiply(p, dt, alpha);
        double pap = dot(p, ap, comm);
        if (!(pap > 0) || !isfinite(rz)) {
            throw runtime_error("PCG breakdown");
        }
        double step = rz / pap;
        // Вдоль направления p обновляем приближение x и соответствующую невязку r.
        for (size_t i = 0; i < x.size(); ++i) {
            x[i] += step * p[i];
            r[i] -= step * ap[i];
        }
        products=precondition();
        residual=sqrt(products[0])/scale;
        const bool restart=residual<=c.tol;
        // Перед остановкой заново вычисляем невязку по исходной системе, чтобы исключить накопленное округление.
        if (restart) {
            ax=a.multiply(x,dt,alpha);
            for (size_t i=0;i<x.size();++i) r[i]=rhs[i]-ax[i];
            products=precondition();
            residual=sqrt(products[0])/scale;
            if (residual<=c.tol) return {it,residual};
        }
        const double next=products[1];
        for (size_t i = 0; i < x.size(); ++i) {
            p[i] = z[i] + (restart ? 0 : next / rz) * p[i];
        }
        rz = next;
    }
    throw runtime_error("PCG iteration limit");
}
inline ofstream file(const filesystem::path &p) {
    ofstream f(p);
    f.exceptions(ios::failbit | ios::badbit);
    f << setprecision(17);
    return f;
}
inline string piece(int rank) {
    ostringstream s;
    s << "field_rank" << setw(4) << setfill('0') << rank << ".vtu";
    return s.str();
}
inline void write_vtu(const Domain &d, const Vec &u) {
    Vec h = d.halo(u);
    int last=min(d.end,d.c.nz),cells=0;
    for(int j=d.begin;j<last;++j)cells+=2*radial_cells(j,d.c);
    vector<int> ids,local((last-d.begin+1)*d.width,-1);
    for(int i=0;i<int(local.size());++i)if(active_node(d.first+i,d.c)){local[i]=int(ids.size());ids.push_back(d.first+i);}
    int points=int(ids.size());
    auto f = file(filesystem::u8path(d.c.out) / piece(d.comm.rank));
    f << "<VTKFile type=\"UnstructuredGrid\" version=\"0.1\" "
         "byte_order=\"LittleEndian\"><UnstructuredGrid><Piece "
         "NumberOfPoints=\""
      << points << "\" NumberOfCells=\"" << cells
      << "\"><Points><DataArray type=\"Float64\" NumberOfComponents=\"3\" "
         "format=\"ascii\">\n";
    for (int i = 0; i < points; ++i) {
        auto p = point(ids[i], d.c);
        f << p.r << ' ' << p.z << " 0\n";
    }
    f << "</DataArray></Points><PointData "
         "Scalars=\"Temperature_C\"><DataArray type=\"Float64\" "
         "Name=\"Temperature_C\" format=\"ascii\">\n";
    for (int i = 0; i < points; ++i) {
        f << d.value(h, ids[i]) + d.c.t0 << '\n';
    }
    f << "</DataArray><DataArray type=\"Int32\" Name=\"GlobalNodeId\" "
         "format=\"ascii\">\n";
    for (int i = 0; i < points; ++i) {
        f << ids[i] << '\n';
    }
    f << "</DataArray></PointData><Cells><DataArray type=\"Int32\" "
         "Name=\"connectivity\" format=\"ascii\">\n";
    for (int j = 0; j < last - d.begin; ++j) {
        for (int i = 0; i < radial_cells(j+d.begin,d.c); ++i) {
            int a0=j*d.width+i;int a=local[a0], b=local[a0+1], c=local[a0+d.width], e=local[a0+d.width+1];
            f << a << ' ' << b << ' ' << e << '\n'
              << a << ' ' << e << ' ' << c << '\n';
        }
    }
    f << "</DataArray><DataArray type=\"Int32\" Name=\"offsets\" "
         "format=\"ascii\">\n";
    for (int i = 1; i <= cells; ++i) {
        f << 3 * i << ' ';
    }
    f << "</DataArray><DataArray type=\"UInt8\" Name=\"types\" "
         "format=\"ascii\">\n";
    for (int i = 0; i < cells; ++i) {
        f << "5 ";
    }
    f << "</DataArray></Cells></Piece></UnstructuredGrid></VTKFile>\n";
    f.close();
}
// Норма ошибки учитывает объём, который представляет элемент при вращении вокруг оси.
inline double l2_error(const Domain &d, const Vec &u, double t) {
    Vec h = d.halo(u);
    double err = 0, norm = 0;
    for (int j = d.begin; j < min(d.end, d.c.nz); ++j) {
        for (int i = 0; i < d.c.nr; ++i) {
            int a = j * d.width + i, b = a + 1, c = a + d.width, e = c + 1;
            for (auto ids :
                 {array<int, 3>{a, b, e}, array<int, 3>{a, e, c}}) {
                Point p[3];
                for (int v = 0; v < 3; ++v) {
                    p[v] = point(ids[v], d.c);
                }
                double det = (p[1].r - p[0].r) * (p[2].z - p[0].z) -
                             (p[2].r - p[0].r) * (p[1].z - p[0].z);
                for (int q = 0; q < 7; ++q) {
                    Point x{0, 0};
                    double uh = 0;
                    for (int v = 0; v < 3; ++v) {
                        x.r += bary[q][v] * p[v].r;
                        x.z += bary[q][v] * p[v].z;
                        uh += bary[q][v] * d.value(h, ids[v]);
                    }
                    double ue = exact(x, t, d.c)[0],
                           w = pi * det * qw[q] * x.r;
                    err += w * (uh - ue) * (uh - ue);
                    norm += w * ue * ue;
                }
            }
        }
    }
    return sqrt(d.comm.reduce(err) / d.comm.reduce(norm));
}
struct Cancelled : runtime_error { Cancelled():runtime_error("Calculation cancelled"){} };
struct Sample {
    double time, minimum, maximum, center, inner, outer, delta;
    // Для скорости нагрева нужна история за полную минуту, поэтому первые значения могут отсутствовать.
    optional<double> rate;
};
struct Observer {
    double output_interval=0;
    function<bool(double)> progress;
    function<void(double,const Vec&)> frame;
    function<double(double)> steam_temperature;
    // Временные точки профиля задают дополнительные границы шагов интегрирования.
    vector<double> knots;
    function<void(const Sample&)> sample;
    function<void(const string&)> summary;
};
inline int run(const Config &c, const Comm &comm, const Observer& observer={}) {
    double start = now();
    Domain d(c, comm);
    auto out = filesystem::u8path(c.out);
    // Консольные программы записывают файлы НИР. В приложении решатель передаёт результаты обработчикам в памяти.
    const bool files = !observer.summary;
    bool owned = false;
    try {
    if (files && comm.rank == 0) {
        if (filesystem::exists(out)) {
            throw runtime_error("Output exists; choose a NEW directory");
        }
        filesystem::create_directories(out);
        owned = true;
        auto f = file(out / "status.json");
        f << "{\"status\":\"running\"}\n";
        auto g = file(out / "input.json");
        g << "{\"case\":\"" << c.test << "\",\"scenario\":\"" << c.scenario
          << "\",\"profile\":\"" << c.profile << "\",\"nr\":" << c.nr
          << ",\"nz\":" << c.nz << ",\"dt_s\":" << c.dt
          << ",\"end_s\":" << c.end << ",\"rho\":" << c.rho
          << ",\"cp\":" << c.cp << ",\"k\":" << c.k
          << ",\"initial_C\":" << c.t0
          << ",\"alpha_initial\":" << c.alpha_initial
          << ",\"target_center_C\":" << c.target
          << ",\"scheme\":\"" << "lumped_p1_orthogonal" << "\""
          << ",\"alpha_convection_base\":" << c.alpha
          << ",\"alpha_convection_effective\":" << convection_alpha(c)
          << ",\"tol\":" << c.tol << ",\"ri_m\":" << c.ri
          << ",\"ro_m\":" << c.ro << ",\"height_m\":" << c.height
          << ",\"flange_m\":" << c.flange << ",\"processes\":" << comm.size
          << ",\"geometry_status\":\"parametric_not_manufacturer_drawing\"}"
             "\n";
    }
    comm.barrier();
    owned = files;
    double assemble_start = now();
    Matrix a(d);
    double assembly = comm.reduce(now() - assemble_start, true);

    Vec u(d.count, 0);
    if (c.test == "mms") {
        for (int i = 0; i < d.count; ++i) {
            u[i] = exact(point(i + d.first, c), 0, c)[0];
        }
    }
    ofstream history, trace;
    if (files && comm.rank == 0) {
        history = file(out / "history.csv");
        history << "time_s,min_C,max_C,center_C,pcg_iterations,true_relative_residual,inner_C,outer_C,wall_delta_C,inner_rate_60s_C_min\n";
        if (c.trace) {
            trace = file(out / "trace.csv");
            trace << "time_s,node_id,temperature_C\n";
        }
    }
    const int mid_layer=extra_cells(c)?(band_begin(c)+band_end(c))/2:c.nz/2;
    const int middle=mid_layer*d.width;
    const int outer_i=d.width-1;
    const double center_r=(c.ri+point(middle+outer_i,c).r)/2;
    int center_left=0;while(center_left+1<outer_i&&point(middle+center_left+1,c).r<center_r)++center_left;
    const double center_fraction=(center_r-point(middle+center_left,c).r)/(point(middle+center_left+1,c).r-point(middle+center_left,c).r);
    double minimum = numeric_limits<double>::infinity(), maximum = -minimum;
    double peak_delta = 0, peak_rate = 0, last_t = 0, last_center = c.t0;
    double peak_delta_time = 0, peak_rate_time = 0, qin = 0;
    constexpr double rate_window=60;
    vector<pair<double,double>> inner_history;
    size_t rate_index=0;
    bool rate_evaluated=false;
    optional<double> reached;
    int steps = 0;
    double next_frame=0;
    double lower_bound_c=c.t0, upper_bound_c=c.t0;
    // Здесь фиксируем показатели одного момента времени для истории прогрева.
    auto record = [&](double t, SolveInfo info, double alpha, double ts) {
        if(observer.frame && t>=next_frame-1e-9){auto full=d.gather(u);if(comm.rank==0)observer.frame(t,full);next_frame=min(c.end,next_frame+observer.output_interval);}
        if(observer.progress){double stop=!observer.progress(t/c.end)?1:0;if(comm.reduce(stop,true)>0)throw Cancelled();}
        double ninf=-numeric_limits<double>::infinity();array<double,5> local{ninf,ninf,ninf,ninf,ninf};
        for(int i=0;i<d.count;++i)if(d.active[i]){local[0]=max(local[0],-u[i]);local[1]=max(local[1],u[i]);}
        if(middle>=d.first&&middle<d.first+d.count){int m=middle-d.first;local[2]=u[m];local[3]=(1-center_fraction)*u[m+center_left]+center_fraction*u[m+center_left+1];local[4]=u[m+outer_i];}
        auto v = comm.maxima(local);
        const double low = -v[0]+c.t0, high = v[1]+c.t0;
        double inner = v[2]+c.t0, center = v[3]+c.t0, outer = v[4]+c.t0;
        inner_history.emplace_back(t,inner);
        double rate=0;
        bool have_rate=t>=rate_window;
        if(have_rate){
            double start=t-rate_window;
            while(rate_index+1<inner_history.size() && inner_history[rate_index+1].first<=start) ++rate_index;
            auto a=inner_history[rate_index], b=inner_history[rate_index+1];
            double old=a.second+(b.second-a.second)*(start-a.first)/(b.first-a.first);
            rate=(inner-old)*60/rate_window;
            rate_evaluated=true;
        }
        double delta = abs(inner-outer);
        minimum = min(minimum, low); maximum = max(maximum, high);
        if (delta > peak_delta) {peak_delta=delta;peak_delta_time=t;}
        if (have_rate && rate > peak_rate) {peak_rate=rate;peak_rate_time=t;}
        if (c.test == "heat") {
            // Пользовательский профиль допускает и охлаждение. Учитываем все значения, заданные к текущему моменту.
            lower_bound_c=min(lower_bound_c,ts);
            upper_bound_c=max(upper_bound_c,ts);
            if (!isfinite(low) || !isfinite(high) || low < lower_bound_c-1e-7 ||
                high > upper_bound_c+1e-7) throw runtime_error("Temperature bound violated");
            const double threshold = c.target - c.target_tolerance;
        if (!reached && center >= threshold) {
                reached = t == 0 ? 0 : last_t+(t-last_t)*(threshold-last_center)/(center-last_center);
            }
            if (t>last_t) {
                double flux = 0;
                for (int i=0;i<d.count;++i) flux+=alpha*a.edge[i]*(ts-c.t0-u[i]);
                qin+=(t-last_t)*comm.reduce(flux);
            }
        }
        last_t=t;last_center=center;
        Vec full;
        if (c.trace) full = d.gather(u);
        if (comm.rank == 0 && observer.sample)
            observer.sample({t,low,high,center,inner,outer,delta,have_rate ? optional<double>(rate) : nullopt});
        if (files && comm.rank == 0) {
            history << t << ',' << low << ',' << high << ',' << center << ',' << info.iterations << ','
                    << info.residual << ',' << inner << ',' << outer << ',' << delta << ',';
            if(have_rate)history << rate;
            history << '\n';
            if (c.trace) for (size_t i=0;i<full.size();++i) if(active_node(int(i),c)) trace << t << ',' << i << ',' << full[i]+c.t0 << '\n';
        }
    };
    double requested = ceil(c.end / c.dt - 1e-12);
    if (!isfinite(requested) || requested > 1000000) throw runtime_error("Too many time steps");
    auto temperature=[&](double t){return observer.steam_temperature ? observer.steam_temperature(t) : steam(t)[1];};
    record(0, {0,0}, 0, temperature(0));
    // Шаг делим в точках смены условий и выдачи результатов, чтобы не пропустить их.
    int requested_steps = int(requested), iterations = 0;
    double solve_seconds = 0, max_residual = 0;
    for (int s=1; s<=requested_steps; ++s) {
        double t=min(s*c.dt,c.end), prev=last_t;
        vector<double> endpoints;
        if (c.test=="heat") {
            if (observer.steam_temperature) {
                auto k=upper_bound(observer.knots.begin(),observer.knots.end(),prev);
                while(k!=observer.knots.end() && *k<t) endpoints.push_back(*k++);
                if(prev<1800 && 1800<t) endpoints.push_back(1800);
            } else {
                for (double knot : {900.,1800.,2700.,4500.,6300.})
                    if (prev<knot && knot<t) endpoints.push_back(knot);
            }
        }
        if(observer.output_interval>0){for(double output=observer.output_interval*floor(prev/observer.output_interval+1);output<t-1e-9;output+=observer.output_interval)if(output>prev+1e-9)endpoints.push_back(output);}
        endpoints.push_back(t);
        sort(endpoints.begin(),endpoints.end());endpoints.erase(unique(endpoints.begin(),endpoints.end()),endpoints.end());
        for (double endpoint : endpoints) {
            double dt=endpoint-prev, alpha=0,ts=0;
            if(c.test=="heat") {
                // Для неявной схемы Эйлера берём условия теплообмена на конец шага.
                alpha=endpoint<=1800 ? c.alpha_initial : convection_alpha(c);
                ts=temperature(endpoint);
            }
            double tic=now();
            // Правая часть объединяет вклад предыдущего слоя и приток тепла за текущий шаг.
            Vec rhs=a.multiply(u,dt,alpha,true);
            for(int i=0;i<d.count;++i)
                rhs[i]=rhs[i]/dt+(c.test=="mms" ? a.load[i]*exp(-endpoint/300) : alpha*a.edge[i]*(ts-c.t0));
            auto info=pcg(a,rhs,u,dt,alpha);
            solve_seconds+=now()-tic;
            iterations+=info.iterations;max_residual=max(max_residual,info.residual);++steps;
            record(endpoint,info,alpha,ts);
            prev=endpoint;
        }
    }
    double energy=0;
    if (c.test=="heat") {
        for (int i=0;i<d.count;++i) energy+=a.lumped_mass[i]*u[i];
        energy=comm.reduce(energy);
    }
    if (files && comm.rank == 0) {
        history.close();
        if (c.trace) {
            trace.close();
        }
    }
    double solver = comm.reduce(solve_seconds, true), error = 0, l2 = 0;
    if (c.test == "mms") {
        for (int i = 0; i < d.count; ++i) {
            error =
                max(error,
                    abs(u[i] - exact(point(i + d.first, c), c.end, c)[0]));
        }
        error = comm.reduce(error, true);
        l2 = l2_error(d, u, c.end);
    }
    double save_start = now();
    if (files) {
        write_vtu(d, u);
        Vec full = d.gather(u);
        comm.barrier();
        if (comm.rank == 0) {
            auto f = file(out / "final.csv");
            f << "node_id,r_m,z_m,temperature_C\n";
            for (size_t i = 0; i < full.size(); ++i) {
                if(!active_node(int(i),c))continue;
                auto p = point(int(i), c);
                f << i << ',' << p.r << ',' << p.z << ',' << full[i] + c.t0
                  << '\n';
            }
            f.close();
            auto v = file(out / "result.pvtu");
            v << "<VTKFile type=\"PUnstructuredGrid\" version=\"0.1\" "
                 "byte_order=\"LittleEndian\"><PUnstructuredGrid "
                 "GhostLevel=\"0\"><PPoints><PDataArray type=\"Float64\" "
                 "NumberOfComponents=\"3\"/></PPoints><PPointData "
                 "Scalars=\"Temperature_C\"><PDataArray type=\"Float64\" "
                 "Name=\"Temperature_C\"/><PDataArray type=\"Int32\" "
                 "Name=\"GlobalNodeId\"/></PPointData>";
            for (int r = 0; r < comm.size; ++r) {
                v << "<Piece Source=\"" << piece(r) << "\"/>";
            }
            v << "</PUnstructuredGrid></VTKFile>\n";
            v.close();
            auto pvd = file(out / "result.pvd");
            pvd << "<VTKFile type=\"Collection\" version=\"0.1\" "
                   "byte_order=\"LittleEndian\"><Collection><DataSet "
                   "timestep=\""
                << c.end
                << "\" file=\"result.pvtu\"/></Collection></VTKFile>\n";
            pvd.close();
        }
        comm.barrier();
    }
    double save = comm.reduce(now() - save_start, true),
           total = comm.reduce(now() - start, true);
    if (comm.rank == 0) {
        ostringstream f;
        f << setprecision(17);
        f << "{\"status\":\"completed\",\"processes\":" << comm.size
          << ",\"nodes\":" << physical_nodes(c)
          << ",\"storage_nodes\":" << size_t(d.width)*(c.nz+1)
          << ",\"triangles\":" << physical_triangles(c)
          << ",\"time_steps\":" << steps
          << ",\"pcg_iterations_total\":" << iterations
          << ",\"max_true_residual\":" << max_residual
          << ",\"assembly_s\":" << assembly << ",\"solver_s\":" << solver
          << ",\"save_s\":" << save << ",\"total_s\":" << total
          << ",\"max_error_C\":";
        if (c.test=="mms") f << error; else f << "null";
        f << ",\"relative_L2\":";
        if (c.test=="mms") f << l2; else f << "null";
        f << ",\"error_evaluated\":" << (c.test=="mms" ? "true" : "false")
          << ",\"min_C\":" << minimum << ",\"max_C\":" << maximum;
        if (c.test=="heat") {
            f << ",\"peak_wall_delta_C\":" << peak_delta << ",\"peak_wall_delta_time_s\":" << peak_delta_time
              << ",\"rate_window_s\":" << rate_window << ",\"max_inner_rate_C_min\":";
            if(rate_evaluated) f << peak_rate; else f << "null";
            f << ",\"max_inner_rate_time_s\":";
            if(rate_evaluated) f << peak_rate_time; else f << "null";
            f << ",\"target_center_C\":" << c.target << ",\"target_reached\":" << (reached ? "true":"false")
              << ",\"target_time_s\":";
            if (reached) f << *reached; else f << "null";
            f << ",\"energy_balance_relative\":" << abs(energy-qin)/max({abs(energy),abs(qin),1.});
        }
        f << ",\"center_C\":"
          << last_center << "}\n";
        if (observer.summary) {
            observer.summary(f.str());
        } else {
            file(out / "summary.json") << f.str();
            auto st = file(out / "status.json");
            st << "{\"status\":\"completed\"}\n";
            st.close();
            auto done = file(out / "COMPLETE");
            done << "All result pieces and summary written successfully.\n";
            done.close();
            cout << setprecision(10) << "scenario=" << c.scenario
                 << " processes=" << comm.size
                 << " center_C=" << last_center
                 << " solver_s=" << solver << '\n';
        }
    }
    comm.barrier();
    return 0;
    } catch (...) {
        // Не изменяем каталог результатов, если он существовал до начала этого запуска.
        if (owned) {
            try {
                auto marker=file(out/("FAILED_rank_"+to_string(comm.rank)));
                marker << "Calculation failed; inspect stderr.\n";marker.close();
                // Перед вызовом MPI_Abort выбираем один процесс для записи общего состояния.
                if (filesystem::create_directory(out/"failure_state")) {
                    auto f=file(out/"status.json");f << "{\"status\":\"failed\"}\n";f.close();
                }
            } catch (...) {}
        }
        throw;
    }
}
} // Конец пространства имён вычислительного ядра.
