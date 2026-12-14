// Вводит путь в настоящее окно выбора файла Qt при автоматической проверке открытия и сохранения
// проекта.

#pragma once
#include <QFileDialog>
#include <QFileInfo>
#include <QLineEdit>

// В Qt 6.10.3 метод selectFile() оставляет имя файла без изменений, если поле ввода в фокусе.
// Исходный код Qt — https://github.com/qt/qtbase/blob/v6.10.3/src/widgets/dialogs/qfiledialog.cpp#L1032
// Вводим абсолютный путь прямо в поле диалога. Метод QFileDialog::accept()
// по-прежнему проверяет наличие файла, режим и подтверждение перезаписи.
inline void enter_test_file_path(QFileDialog* dialog,const QString& path){
    auto edit=dialog->findChild<QLineEdit*>("fileNameEdit");
    if(!edit)qFatal("Expected the Qt widget-based file dialog filename input");
    // Явно передаём фокус полю, чтобы проверить тот же путь ввода, что и при работе с клавиатурой.
    edit->setFocus(Qt::OtherFocusReason);
    edit->setText(QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()));
}
