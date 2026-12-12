#pragma once
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>

// selectFile() deliberately leaves a focused filename edit untouched in Qt 6.10.3:
// https://github.com/qt/qtbase/blob/v6.10.3/src/widgets/dialogs/qfiledialog.cpp#L1032
// Enter the absolute path through the real widget instead; QFileDialog::accept()
// still validates existence, mode and overwrite confirmation normally.
inline void enter_test_file_path(QFileDialog* dialog,const QString& path){
    auto edit=dialog->findChild<QLineEdit*>("fileNameEdit");
    if(!edit)qFatal("Expected the Qt widget-based file dialog filename input");
    edit->setFocus(Qt::OtherFocusReason);
    edit->setText(QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()));
}
