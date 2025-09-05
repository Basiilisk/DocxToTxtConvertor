#include <QCoreApplication>

#include <QDateTime>
#include <QDebug>
#include <QDirIterator>
#include <QProcess>
#include <QRegularExpression>

static bool convertBatchToTxt(const QString& sofficeExe,
                              const QStringList& docsInSameDir, const QString& outDir)
{
    if (docsInSameDir.isEmpty()) return true;
    //const QString outDir = QFileInfo(docsInSameDir.first()).absolutePath();

    QStringList args{
        "--headless", "--nologo", "--nodefault", "--norestore", "--nolockcheck",
        "--convert-to", "txt:Text (encoded):UTF8",
        "--outdir", outDir
    };
    args += docsInSameDir; // QProcess handles quoting for spaces

    QProcess p;
    p.start(sofficeExe, args);
    if (!p.waitForStarted(30000)) return false;
    if (!p.waitForFinished(-1))   return false;

    // Optional: check exit code or stderr here (p.readAllStandardError()).
    return (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0);
}
static QString sofficePath()
{
    // If LibreOffice is on PATH, just return "soffice".
    // Otherwise, hardcode the typical Windows path:
    QString p = "soffice";
    const QString lo = R"(C:\Program Files\LibreOffice\program\soffice.exe)";
    if (QFileInfo::exists(lo)) return lo;
    return p;
}

// Convert a single .docx file to .doc in a specified output directory.
// Returns true if success, and sets outDocPath to the new .doc file path.
bool convertDocxToDoc_LO(const QString& docxPath,
                         const QString& outDir,
                         QString* outDocPath = nullptr)
{
    QFileInfo inFi(docxPath);
    if (!inFi.exists() || !inFi.isFile()) {
        qWarning() << "Input not found:" << docxPath;
        return false;
    }

    QDir outD(outDir);
    if (!outD.exists()) {
        if (!outD.mkpath(".")) {
            qWarning() << "Could not create output dir:" << outDir;
            return false;
        }
    }

    const QString outDoc = outD.absoluteFilePath(inFi.completeBaseName() + ".doc");

    QStringList args {
        "--headless","--nologo","--nodefault","--norestore","--nolockcheck",
        "--convert-to", R"(doc:MS Word 97)",
        inFi.absoluteFilePath(),
        "--outdir", outD.absolutePath()
    };

    QProcess proc;
    proc.start(sofficePath(), args);
    if (!proc.waitForStarted(30000)) {
        qWarning() << "Failed to start soffice";
        return false;
    }
    proc.waitForFinished(-1);

    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        qWarning().noquote() << "LibreOffice failed. Stderr:\n" << proc.readAllStandardError();
        return false;
    }

    if (!QFileInfo::exists(outDoc)) {
        qWarning() << "Expected output not found:" << outDoc;
        return false;
    }

    if (outDocPath) *outDocPath = outDoc;
    return true;
}

// Convert all .docx under rootDir, outputting .doc files to outDir.
int convertAllDocxInTree(const QString& rootDir, const QString& outDir)
{
    int ok = 0, total = 0;

    QDirIterator it(rootDir, {"*.docx"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString in = it.next();
        ++total;

        QString outPath;
        if (convertDocxToDoc_LO(in, outDir, &outPath)) {
            ++ok;
            qInfo() << "Converted:" << in << "->" << outPath;
        }
    }

    if(ok != total)
        return -2;

    qInfo() << "Converted .docx to .doc" << ok << "of" << total << "files to" << outDir;
    return 0;
}

int makeAllConvert(const QString root, const QString outConvertedDoc)
{
    int err = 0;
    const QString docxToDoc = outConvertedDoc + R"(/DocxToDoc)";
    const QString docToTxt = outConvertedDoc + R"(/DocToTxt)";

    bool success = QDir().mkpath(docxToDoc);
    if(!success)
    {
        qDebug() << "\n !Error: can't find or create" << docxToDoc;
        return -1;
    }

    success = QDir().mkpath(docToTxt);
    if(!success)
    {
        qDebug() << "\n !Error: can't find or create" << docToTxt;
        return -1;
    }

    // 1) Path to LibreOffice soffice.exe
    // If LibreOffice is in PATH, just use "soffice".

    // 2) Root folder to scan (pass as arg or use current dir)

    // 3) Converte all .docx to .doc
    err = convertAllDocxInTree(root, docxToDoc);
    if(err != 0)
    {
        qDebug() << "\n !Error: convertAllDocxInTree" << err;
        return err;
    }

    // 4) Gather .doc files grouped by directory (keeps --outdir simple)
    QHash<QString, QStringList> byDir;
    for (QDirIterator it(root, {"*.doc"}, QDir::Files, QDirIterator::Subdirectories);
         it.hasNext();) {
        const QString path = it.next();
        byDir[QFileInfo(path).absolutePath()].push_back(path);
    }

    // 5) Gather .doc files grouped by directory (keeps --outdir simple)
    for (QDirIterator it(docxToDoc, {"*.doc"}, QDir::Files, QDirIterator::Subdirectories);
         it.hasNext();) {
        const QString path = it.next();
        byDir[QFileInfo(path).absolutePath()].push_back(path);
    }

    // 6) Convert in manageable batches to reduce process startups
    constexpr int BATCH_SIZE = 50;
    int total = 0, okCount = 0;

    for (auto it = byDir.begin(); it != byDir.end(); ++it) {
        const QStringList& files = it.value();
        for (int i = 0; i < files.size(); i += BATCH_SIZE) {
            QStringList chunk = files.mid(i, BATCH_SIZE);
            total += chunk.size();
            bool ok = convertBatchToTxt(sofficePath(), chunk, docToTxt);
            if (ok) okCount += chunk.size();
            qDebug() << "Converted" << qMin(i + BATCH_SIZE, files.size())
                     << "/" << files.size() << "in" << it.key();
        }
    }

    qDebug() << "\n\nDone. Converted" << okCount << "of" << total << "files to .txt";

    return err;
}

int main(int argc, char *argv[])
{
    QCoreApplication a(argc, argv);

    int err = 0;
    qDebug() << "\t______ToTxtConvertor______";
    const QDateTime tsStart = QDateTime::currentDateTime();
    qDebug() << "Start converting: " << tsStart.toString("yyyy-MM-dd hh:mm:ss");

    ///
    ///
    QString rootDir, resultDir;

    QFile file("ConvertorPaths.txt");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCritical() << "Cannot open file!";
        return 1;
    }

    QTextStream in(&file);

    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty()) continue;

        QStringList parts = line.split("=", Qt::KeepEmptyParts);
        if (parts.size() < 2) continue;

        QString key   = parts[0].trimmed();
        QString value = parts.mid(1).join("=")
                            .trimmed()
                            .remove('"'); // remove quotes if present

        if (key == "RootDir")
            rootDir = QDir::fromNativeSeparators(value);
        else if (key == "ResultDir")
            resultDir = QDir::fromNativeSeparators(value);

        const QString OutConverted = resultDir + R"(\ConvertedToTxt)";
    }

    // Print back in Windows-style paths
    qDebug() << "RootDir   =" << rootDir;
    qDebug() << "ResultDir =" << resultDir;

    err = makeAllConvert(rootDir, resultDir);

    // End part
    const QDateTime tsEnd = QDateTime::currentDateTime();
    if(err != 0)
    {
        qDebug() << "!!!Error: program finished with error" << err << tsEnd.toString("yyyy-MM-dd hh:mm:ss");
    }

    qint64 timeMSecRunProg = tsStart.msecsTo(tsEnd);
    quint64 secRun = timeMSecRunProg / 1000;
    quint64 mSecRun = timeMSecRunProg % 1000;
    QString showSec = QString("%1.%2 sec")
                          .arg(secRun)
                          .arg(mSecRun, 2, 10, QChar('0'));

    qDebug() << "\nProgram successfull finished" << tsEnd.toString("yyyy-MM-dd hh:mm:ss") << "\nProgram was running:" << showSec;

    return a.exec();
}
