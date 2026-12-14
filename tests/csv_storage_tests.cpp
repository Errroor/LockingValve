// Проверяет запись CSV на диск и сохранность предыдущего файла при ошибках выгрузки.

#include "csv_fixture.hpp"
#include <QtTest>
#include <iostream>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
using namespace std;

class CsvStorageTests:public QObject {
    Q_OBJECT
private slots:
    void writesAllSchemasAndKeepsSourceFiles(){QTemporaryDir dir;auto source=csvFixture(dir.path());for(auto kind:{lockingvalve::CsvKind::Summary,lockingvalve::CsvKind::Field,lockingvalve::CsvKind::ControlPoints}){auto path=dir.filePath(QString::fromLatin1(lockingvalve::csv_kind_name(kind))+".csv");auto stats=csv_export::save(path,kind,source);QVERIFY(stats.rows>0);QCOMPARE(qint64(stats.bytes),QFileInfo(path).size());}for(const auto& item:source.items)QVERIFY(QFile::exists(item.resultPath));}
    // Ошибка проверки данных или превышение лимита не должны повредить файл на диске.
    void validationAndSizeFailurePreservePreviousFile(){QTemporaryDir dir;auto source=csvFixture(dir.path());auto path=dir.filePath("existing.csv");csv_export::save(path,lockingvalve::CsvKind::Field,source);auto before=project_archive::read(path,1000000);QVERIFY_THROWS_EXCEPTION(invalid_argument,csv_export::save(path,lockingvalve::CsvKind::Field,source,1));QCOMPARE(project_archive::read(path,1000000),before);QFile corrupt(source.items[1].resultPath);QVERIFY(corrupt.open(QIODevice::WriteOnly));corrupt.write("{broken");corrupt.close();QVERIFY_THROWS_EXCEPTION(exception,csv_export::save(path,lockingvalve::CsvKind::Field,source));QCOMPARE(project_archive::read(path,1000000),before);}
    void atomicReplacementFailureAndRetry(){QTemporaryDir dir;auto source=csvFixture(dir.path());auto path=dir.filePath("existing.csv");csv_export::save(path,lockingvalve::CsvKind::Summary,source);auto before=project_archive::read(path,1000000);
#ifdef Q_OS_WIN
        auto name=path.toStdWString();HANDLE handle=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(handle!=INVALID_HANDLE_VALUE);bool rejected=false;try{csv_export::save(path,lockingvalve::CsvKind::Field,source);}catch(const exception&){rejected=true;}CloseHandle(handle);QVERIFY(rejected);QCOMPARE(project_archive::read(path,1000000),before);
#endif
        QVERIFY_THROWS_EXCEPTION(runtime_error,csv_export::save(dir.filePath("missing/out.csv"),lockingvalve::CsvKind::Field,source));csv_export::save(path,lockingvalve::CsvKind::Field,source);QVERIFY(project_archive::read(path,1000000)!=before);
    }
    void pointsCorruptionDoesNotBlockOtherSchemas(){QTemporaryDir dir;auto source=csvFixture(dir.path());auto points=QFileInfo(source.items[0].resultPath).absolutePath()+"/control-points.json";QFile file(points);QVERIFY(file.open(QIODevice::WriteOnly));file.write("{bad");file.close();QVERIFY_THROWS_EXCEPTION(exception,csv_export::save(dir.filePath("points.csv"),lockingvalve::CsvKind::ControlPoints,source));QVERIFY(!QFile::exists(dir.filePath("points.csv")));QVERIFY(csv_export::save(dir.filePath("field.csv"),lockingvalve::CsvKind::Field,source).rows>0);}
    void outputCannotReplaceSourceOrControlPoints(){QTemporaryDir dir;auto source=csvFixture(dir.path());auto input=source.items[0].resultPath;auto before=project_archive::read(input,1000000);QVERIFY_THROWS_EXCEPTION(invalid_argument,csv_export::save(input,lockingvalve::CsvKind::Summary,source));QCOMPARE(project_archive::read(input,1000000),before);auto alias=QFileInfo(input).absolutePath()+"/./"+QFileInfo(input).fileName();QVERIFY_THROWS_EXCEPTION(invalid_argument,csv_export::save(alias,lockingvalve::CsvKind::Field,source));auto points=QFileInfo(input).absolutePath()+"/control-points.json";before=project_archive::read(points,1000000);QVERIFY_THROWS_EXCEPTION(invalid_argument,csv_export::save(points,lockingvalve::CsvKind::Summary,source));QCOMPARE(project_archive::read(points,1000000),before);}
};
int main(int argc,char** argv){QCoreApplication app(argc,argv);if(app.arguments().size()==3&&app.arguments()[1]=="--fixtures"){try{csvWriteFixtures(app.arguments()[2]);return 0;}catch(const exception& error){cerr<<error.what()<<'\n';return 1;}}CsvStorageTests tests;return QTest::qExec(&tests,argc,argv);}
#include "csv_storage_tests.moc"
