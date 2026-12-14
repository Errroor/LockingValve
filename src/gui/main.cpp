// Точка входа в графическое приложение. Создаёт объект Qt и главное окно, затем запускает
// обработку действий пользователя.

#include "window.hpp"

#ifndef LOCKINGVALVE_GUI_TEST
int main(int argc,char** argv) {
    // Объект приложения создаём раньше окна, поскольку он управляет событиями всех виджетов.
    QApplication app(argc,argv);
    Window window;
    window.show();
    return app.exec();
}
#endif
