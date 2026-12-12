param([string]$Compiler = 'g++')
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path build-gcc | Out-Null
& $Compiler -std=c++17 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp tests/core_tests.cpp -o build-gcc/core_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Core test build failed' }
& './build-gcc/core_tests.exe' examples
if ($LASTEXITCODE -ne 0) { throw 'Core tests failed' }
& $Compiler -std=c++17 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp tests/boundary_tests.cpp -o build-gcc/boundary_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Boundary test build failed' }
& './build-gcc/boundary_tests.exe' examples
if ($LASTEXITCODE -ne 0) { throw 'Boundary tests failed' }
& $Compiler -std=c++17 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp tests/criteria_tests.cpp -o build-gcc/criteria_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Criteria test build failed' }
& './build-gcc/criteria_tests.exe' examples
if ($LASTEXITCODE -ne 0) { throw 'Criteria tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp tests/solver_tests.cpp -o build-gcc/solver_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Solver test build failed' }
& './build-gcc/solver_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Solver tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp src/core/comparison.cpp tests/comparison_tests.cpp -o build-gcc/comparison_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Comparison test build failed' }
& './build-gcc/comparison_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Comparison tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp src/core/control_points.cpp tests/control_point_tests.cpp -o build-gcc/control_point_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Control point test build failed' }
& './build-gcc/control_point_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Control point tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp src/core/control_points.cpp src/core/metrics.cpp tests/metrics_tests.cpp -o build-gcc/metrics_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Metric test build failed' }
& './build-gcc/metrics_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Metric tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp src/core/control_points.cpp src/core/metrics.cpp src/core/constraint_check.cpp tests/constraint_check_tests.cpp -o build-gcc/constraint_check_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Constraint test build failed' }
& './build-gcc/constraint_check_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Constraint tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp src/core/control_points.cpp src/core/metrics.cpp src/core/constraint_check.cpp src/core/ranking.cpp tests/ranking_tests.cpp -o build-gcc/ranking_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Ranking test build failed' }
& './build-gcc/ranking_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Ranking tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp src/core/control_points.cpp src/core/metrics.cpp src/core/constraint_check.cpp src/core/ranking.cpp src/core/decision.cpp tests/decision_tests.cpp -o build-gcc/decision_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'Decision test build failed' }
& './build-gcc/decision_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'Decision tests failed' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/core/solver.cpp src/core/control_points.cpp src/core/metrics.cpp src/core/constraint_check.cpp src/core/ranking.cpp src/core/decision.cpp src/core/csv.cpp tests/csv_tests.cpp -o build-gcc/csv_tests.exe
if ($LASTEXITCODE -ne 0) { throw 'CSV test build failed' }
& './build-gcc/csv_tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'CSV tests failed' }
& $Compiler -std=c++17 -Wall -Wextra -Wpedantic -Iinclude -Ivendor src/core/fem.cpp src/core/project.cpp src/core/boundaries.cpp src/core/criteria.cpp src/cli.cpp -o build-gcc/lockingvalve_cli.exe
if ($LASTEXITCODE -ne 0) { throw 'CLI build failed' }
