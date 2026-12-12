#include "window.hpp"

#ifndef LOCKINGVALVE_GUI_TEST
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    Window window;
    window.show();
    return app.exec();
}
#endif
