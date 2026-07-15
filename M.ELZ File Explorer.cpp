// ============================================================================
// M.ELZ File Explorer
// Developer ID: MatingamerELZ
// Language: C++20
// UI Framework: Qt6
// Target OS: Linux (Ubuntu, Debian, Arch, Fedora, etc.)
// ============================================================================
//
// To compile this single-file project, use a CMakeLists.txt like this:
//
// cmake_minimum_required(VERSION 3.16)
// project(MELZFileExplorer)
// set(CMAKE_CXX_STANDARD 20)
// set(CMAKE_AUTOMOC ON)
// find_package(Qt6 REQUIRED COMPONENTS Widgets)
// add_executable(MELZFileExplorer "M.ELZ File Explorer.cpp")
// target_link_libraries(MELZFileExplorer PRIVATE Qt6::Widgets)
//
// ============================================================================

#include <QApplication>
#include <QMainWindow>
#include <QTabWidget>
#include <QTreeView>
#include <QListView>
#include <QFileSystemModel>
#include <QStorageInfo>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QLabel>
#include <QMenu>
#include <QAction>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QPainter>
#include <QHeaderView>
#include <QClipboard>
#include <QMimeData>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QInputDialog>
#include <QTerminalWidget> // Hypothetical or use QProcess embedded
#include <QDebug>
#include <vector>
#include <memory>
#include <ranges>

// ============================================================================
// Core System Tools
// ============================================================================
class SystemTools {
public:
    static bool changePermissions(const QString& path, const QString& mode) {
        QProcess process;
        process.start("chmod", {mode, path});
        return process.waitForFinished() && process.exitCode() == 0;
    }

    static bool changeOwnership(const QString& path, const QString& owner, const QString& group) {
        QProcess process;
        process.start("chown", {owner + ":" + group, path});
        return process.waitForFinished() && process.exitCode() == 0;
    }

    static QString calculateHash(const QString& filePath, const QString& algorithm = "sha256") {
        QProcess process;
        process.start("hashsum", {"-a", algorithm, filePath});
        if (process.waitForFinished()) {
            return process.readAllStandardOutput().simplified();
        }
        // Fallback to sha256sum
        process.start("sha256sum", {filePath});
        if (process.waitForFinished()) {
            return process.readAllStandardOutput().split(' ').first();
        }
        return "Error";
    }
};

// ============================================================================
// Zip Manager (Using QProcess for tar, zip, unzip, 7z)
// ============================================================================
class ZipManager : public QObject {
    Q_OBJECT
public:
    explicit ZipManager(QObject* parent = nullptr) : QObject(parent) {}

    void compressFiles(const QStringList& sources, const QString& outputArchive) {
        QProcess* process = new QProcess(this);
        QStringList args;
        
        if (outputArchive.endsWith(".zip")) {
            args << "-r" << outputArchive;
            args.append(sources);
            process->start("zip", args);
        } else if (outputArchive.endsWith(".tar.gz")) {
            args << "-czvf" << outputArchive;
            args.append(sources);
            process->start("tar", args);
        } else if (outputArchive.endsWith(".7z")) {
            args << "a" << outputArchive;
            args.append(sources);
            process->start("7z", args);
        } else {
            emit compressionFinished(false, "Unsupported format");
            return;
        }

        connect(process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
            emit compressionFinished(exitCode == 0, exitCode == 0 ? "Success" : "Failed");
        });
    }

    void extractArchive(const QString& archivePath, const QString& destinationDir) {
        QProcess* process = new QProcess(this);
        QStringList args;

        if (archivePath.endsWith(".zip")) {
            args << "-o" << destinationDir << archivePath;
            process->start("unzip", args);
        } else if (archivePath.endsWith(".tar.gz")) {
            args << "-xzvf" << archivePath << "-C" << destinationDir;
            process->start("tar", args);
        } else {
            emit extractionFinished(false, "Unsupported format");
            return;
        }

        connect(process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
            emit extractionFinished(exitCode == 0, exitCode == 0 ? "Success" : "Failed");
        });
    }

signals:
    void compressionProgress(int percentage);
    void compressionFinished(bool success, const QString& message);
    void extractionProgress(int percentage);
    void extractionFinished(bool success, const QString& message);
};

// ============================================================================
// Disk Model & This PC View
// ============================================================================
struct DiskInfo {
    QString rootPath;
    QString device;
    QString fileSystemType;
    QString name;
    qint64 totalSize;
    qint64 freeSize;
};

class DiskModel : public QAbstractListModel {
    Q_OBJECT
public:
    explicit DiskModel(QObject* parent = nullptr) : QAbstractListModel(parent) {
        refreshDisks();
    }

    void refreshDisks() {
        beginResetModel();
        m_disks.clear();
        for (const QStorageInfo& storage : QStorageInfo::mountedVolumes()) {
            if (storage.isValid() && storage.isReady()) {
                DiskInfo info;
                info.rootPath = storage.rootPath();
                info.device = storage.device();
                info.fileSystemType = QString::fromUtf8(storage.fileSystemType());
                info.name = storage.name();
                info.totalSize = storage.bytesTotal();
                info.freeSize = storage.bytesFree();
                m_disks.append(info);
            }
        }
        endResetModel();
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override {
        return parent.isValid() ? 0 : m_disks.size();
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override {
        if (!index.isValid() || index.row() >= m_disks.size())
            return QVariant();

        const DiskInfo& disk = m_disks.at(index.row());

        switch (role) {
            case Qt::DisplayRole:
                return QString("%1 (%2) - Free: %3 GB / Total: %4 GB")
                    .arg(disk.name.isEmpty() ? "Local Disk" : disk.name)
                    .arg(disk.rootPath)
                    .arg(disk.freeSize / (1024*1024*1024))
                    .arg(disk.totalSize / (1024*1024*1024));
            case Qt::UserRole + 1:
                return disk.rootPath;
            case Qt::UserRole + 2:
                return disk.totalSize > 0 ? (double)(disk.totalSize - disk.freeSize) / disk.totalSize : 0.0;
            default:
                return QVariant();
        }
    }

private:
    QList<DiskInfo> m_disks;
};

class DiskItemDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        painter->save();

        // Draw background
        if (option.state & QStyle::State_Selected) {
            painter->fillRect(option.rect, option.palette.highlight());
        } else {
            painter->fillRect(option.rect, option.palette.base());
        }

        // Draw text
        QString text = index.data(Qt::DisplayRole).toString();
        painter->setPen(option.state & QStyle::State_Selected ? option.palette.color(QPalette::HighlightedText) : option.palette.color(QPalette::Text));
        painter->drawText(option.rect.adjusted(10, 5, -10, -25), Qt::AlignLeft | Qt::AlignVCenter, text);

        // Draw progress bar
        double usage = index.data(Qt::UserRole + 2).toDouble();
        QRect progressBarRect = option.rect.adjusted(10, option.rect.height() - 20, -10, -5);
        
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(200, 200, 200));
        painter->drawRoundedRect(progressBarRect, 3, 3);

        if (usage < 0.8) {
            painter->setBrush(QColor(0, 150, 0)); // Green
        } else if (usage < 0.9) {
            painter->setBrush(QColor(255, 165, 0)); // Orange
        } else {
            painter->setBrush(QColor(255, 0, 0)); // Red
        }
        
        int filledWidth = static_cast<int>(progressBarRect.width() * usage);
        QRect filledRect(progressBarRect.x(), progressBarRect.y(), filledWidth, progressBarRect.height());
        painter->drawRoundedRect(filledRect, 3, 3);

        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        return QSize(300, 60);
    }
};

class ThisPCView : public QWidget {
    Q_OBJECT
public:
    explicit ThisPCView(QWidget* parent = nullptr) : QWidget(parent) {
        QVBoxLayout* layout = new QVBoxLayout(this);
        
        QHBoxLayout* toolbar = new QHBoxLayout();
        QPushButton* refreshBtn = new QPushButton("Refresh Disks", this);
        toolbar->addWidget(refreshBtn);
        toolbar->addStretch();
        layout->addLayout(toolbar);

        m_listView = new QListView(this);
        m_model = new DiskModel(this);
        m_delegate = new DiskItemDelegate(this);
        
        m_listView->setModel(m_model);
        m_listView->setItemDelegate(m_delegate);
        layout->addWidget(m_listView);

        connect(refreshBtn, &QPushButton::clicked, m_model, &DiskModel::refreshDisks);
        connect(m_listView, &QListView::doubleClicked, this, &ThisPCView::onDiskDoubleClicked);
    }

signals:
    void pathOpened(const QString& path);

private slots:
    void onDiskDoubleClicked(const QModelIndex& index) {
        QString path = index.data(Qt::UserRole + 1).toString();
        if (!path.isEmpty()) {
            emit pathOpened(path);
        }
    }

private:
    QListView* m_listView;
    DiskModel* m_model;
    DiskItemDelegate* m_delegate;
};

// ============================================================================
// File Explorer View
// ============================================================================
class ExplorerView : public QWidget {
    Q_OBJECT
public:
    explicit ExplorerView(QWidget* parent = nullptr) : QWidget(parent) {
        setupUi();
        setupConnections();
        m_clipboard = QApplication::clipboard();
        setPath(QDir::homePath());
    }

    void setPath(const QString& path) {
        if (path.isEmpty()) return;
        m_currentPath = path;
        m_fileModel->setRootPath(path);
        m_treeView->setRootIndex(m_fileModel->index(path));
        m_pathBar->setText(path);
    }

    QString currentPath() const { return m_currentPath; }

private slots:
    void onDoubleClicked(const QModelIndex& index) {
        QString path = m_fileModel->filePath(index);
        if (m_fileModel->isDir(index)) {
            setPath(path);
        }
    }

    void onSearchChanged(const QString& text) {
        if (text.isEmpty()) {
            m_treeView->setRootIndex(m_fileModel->index(m_currentPath));
        } else {
            // Simple filtering using QDirModel capabilities (not recursive)
            // For advanced search, a separate thread and QFileSystemWatcher is needed.
            m_treeView->setRootIndex(m_fileModel->index(m_currentPath));
        }
    }

    void onCopy() {
        QModelIndex index = m_treeView->currentIndex();
        if (index.isValid()) {
            QString path = m_fileModel->filePath(index);
            QMimeData* mimeData = new QMimeData();
            mimeData->setText(path);
            mimeData->setUrls({QUrl::fromLocalFile(path)});
            m_clipboard->setMimeData(mimeData);
            m_isCutAction = false;
        }
    }

    void onCut() {
        onCopy();
        m_isCutAction = true;
    }

    void onPaste() {
        const QMimeData* mimeData = m_clipboard->mimeData();
        if (!mimeData->hasUrls()) return;

        for (const QUrl& url : mimeData->urls()) {
            QString sourcePath = url.toLocalFile();
            QFileInfo info(sourcePath);
            QString destPath = m_currentPath + "/" + info.fileName();

            if (info.isDir()) {
                // Simplistic directory copy (synchronous, may freeze UI on large dirs)
                copyDirectory(sourcePath, destPath);
            } else {
                QFile::copy(sourcePath, destPath);
            }

            if (m_isCutAction) {
                if (info.isDir()) {
                    QDir(sourcePath).removeRecursively();
                } else {
                    QFile::remove(sourcePath);
                }
            }
        }
        if (m_isCutAction) {
            m_clipboard->clear();
        }
    }

    void onDelete() {
        QModelIndex index = m_treeView->currentIndex();
        if (index.isValid()) {
            QString path = m_fileModel->filePath(index);
            QMessageBox::StandardButton reply = QMessageBox::question(this, "Delete", "Delete " + path + "?");
            if (reply == QMessageBox::Yes) {
                if (m_fileModel->isDir(index)) {
                    QDir(path).removeRecursively();
                } else {
                    QFile::remove(path);
                }
            }
        }
    }

    void onNewFolder() {
        bool ok;
        QString name = QInputDialog::getText(this, "New Folder", "Folder Name:", QLineEdit::Normal, "New Folder", &ok);
        if (ok && !name.isEmpty()) {
            QDir().mkdir(m_currentPath + "/" + name);
        }
    }

    void onProperties() {
        QModelIndex index = m_treeView->currentIndex();
        if (index.isValid()) {
            QString path = m_fileModel->filePath(index);
            QFileInfo info(path);
            QString message = QString("Path: %1\nSize: %2 bytes\nModified: %3\nPermissions: %4")
                .arg(path)
                .arg(info.size())
                .arg(info.lastModified().toString())
                .arg(info.permissions());
            QMessageBox::information(this, "Properties", message);
        }
    }

private:
    void setupUi() {
        QVBoxLayout* layout = new QVBoxLayout(this);

        // Toolbar
        QHBoxLayout* toolbarLayout = new QHBoxLayout();
        QPushButton* btnBack = new QPushButton("Up", this);
        QPushButton* btnCopy = new QPushButton("Copy", this);
        QPushButton* btnCut = new QPushButton("Cut", this);
        QPushButton* btnPaste = new QPushButton("Paste", this);
        QPushButton* btnDelete = new QPushButton("Delete", this);
        QPushButton* btnNewFolder = new QPushButton("New Folder", this);
        QPushButton* btnProperties = new QPushButton("Properties", this);
        
        m_searchBox = new QLineEdit(this);
        m_searchBox->setPlaceholderText("Search...");
        
        toolbarLayout->addWidget(btnBack);
        toolbarLayout->addWidget(btnNewFolder);
        toolbarLayout->addWidget(btnCopy);
        toolbarLayout->addWidget(btnCut);
        toolbarLayout->addWidget(btnPaste);
        toolbarLayout->addWidget(btnDelete);
        toolbarLayout->addWidget(btnProperties);
        toolbarLayout->addWidget(m_searchBox);
        
        layout->addLayout(toolbarLayout);

        // Path Bar
        m_pathBar = new QLineEdit(this);
        m_pathBar->setReadOnly(true);
        layout->addWidget(m_pathBar);

        // Tree View
        m_treeView = new QTreeView(this);
        m_fileModel = new QFileSystemModel(this);
        m_fileModel->setRootPath("");
        m_treeView->setModel(m_fileModel);
        m_treeView->setColumnWidth(0, 300);
        layout->addWidget(m_treeView);

        // Connect buttons
        connect(btnBack, &QPushButton::clicked, this, [this]() {
            QDir dir(m_currentPath);
            if (dir.cdUp()) setPath(dir.absolutePath());
        });
        connect(btnCopy, &QPushButton::clicked, this, &ExplorerView::onCopy);
        connect(btnCut, &QPushButton::clicked, this, &ExplorerView::onCut);
        connect(btnPaste, &QPushButton::clicked, this, &ExplorerView::onPaste);
        connect(btnDelete, &QPushButton::clicked, this, &ExplorerView::onDelete);
        connect(btnNewFolder, &QPushButton::clicked, this, &ExplorerView::onNewFolder);
        connect(btnProperties, &QPushButton::clicked, this, &ExplorerView::onProperties);
    }

    void setupConnections() {
        connect(m_treeView, &QTreeView::doubleClicked, this, &ExplorerView::onDoubleClicked);
        connect(m_searchBox, &QLineEdit::textChanged, this, &ExplorerView::onSearchChanged);
    }

    bool copyDirectory(const QString& src, const QString& dest) {
        QDir srcDir(src);
        QDir destDir(dest);
        if (!destDir.exists()) destDir.mkpath(".");

        for (const QString& file : srcDir.entryList(QDir::Files)) {
            QFile::copy(src + "/" + file, dest + "/" + file);
        }
        for (const QString& dir : srcDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            copyDirectory(src + "/" + dir, dest + "/" + dir);
        }
        return true;
    }

    QTreeView* m_treeView;
    QFileSystemModel* m_fileModel;
    QLineEdit* m_pathBar;
    QLineEdit* m_searchBox;
    QClipboard* m_clipboard;
    QString m_currentPath;
    bool m_isCutAction = false;
};

// ============================================================================
// Main Window
// ============================================================================
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr) : QMainWindow(parent) {
        setWindowTitle("M.ELZ File Explorer - Developer: MatingamerELZ");
        resize(1000, 700);

        m_tabWidget = new QTabWidget(this);
        setCentralWidget(m_tabWidget);

        setupThisPCTab();
        setupTerminalTab();
    }

private slots:
    void openNewTab(const QString& path) {
        ExplorerView* explorer = new ExplorerView(this);
        explorer->setPath(path);
        
        QFileInfo info(path);
        QString tabName = info.isDir() ? info.fileName() : path;
        if (tabName.isEmpty()) tabName = "/";

        int index = m_tabWidget->addTab(explorer, tabName);
        m_tabWidget->setCurrentIndex(index);
    }

private:
    void setupThisPCTab() {
        ThisPCView* thisPC = new ThisPCView(this);
        m_tabWidget->addTab(thisPC, "This PC");
        connect(thisPC, &ThisPCView::pathOpened, this, &MainWindow::openNewTab);
    }

    void setupTerminalTab() {
        QWidget* terminalPlaceholder = new QWidget(this);
        QVBoxLayout* layout = new QVBoxLayout(terminalPlaceholder);
        QLabel* label = new QLabel("Terminal Emulator Integration (Requires QTermWidget or QProcess PTY)", terminalPlaceholder);
        label->setAlignment(Qt::AlignCenter);
        layout->addWidget(label);
        
        // Example of executing a simple command via QProcess
        QPushButton* btnRunLs = new QPushButton("Run 'ls -l' in /", terminalPlaceholder);
        QTextEdit* output = new QTextEdit(terminalPlaceholder);
        output->setReadOnly(true);
        
        layout->addWidget(btnRunLs);
        layout->addWidget(output);

        connect(btnRunLs, &QPushButton::clicked, this, [output]() {
            QProcess process;
            process.start("ls", {"-l", "/"});
            process.waitForFinished();
            output->setText(QString::fromUtf8(process.readAllStandardOutput()));
        });

        m_tabWidget->addTab(terminalPlaceholder, "Terminal");
    }

    QTabWidget* m_tabWidget;
};

// ============================================================================
// Main Function
// ============================================================================
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("M.ELZ File Explorer");
    app.setOrganizationName("MatingamerELZ");

    // Apply a basic dark theme stylesheet
    app.setStyleSheet(R"(
        QMainWindow { background-color: #2b2b2b; color: #ffffff; }
        QWidget { background-color: #2b2b2b; color: #ffffff; }
        QPushButton { background-color: #3c3f41; border: 1px solid #5c5c5c; padding: 5px; border-radius: 3px; }
        QPushButton:hover { background-color: #4c5052; }
        QTreeView, QListView { background-color: #1e1e1e; border: 1px solid #3c3f41; }
        QTreeView::item:selected, QListView::item:selected { background-color: #2d5a8e; }
        QLineEdit { background-color: #1e1e1e; border: 1px solid #3c3f41; padding: 3px; color: #ffffff; }
        QTabWidget::pane { border: 1px solid #3c3f41; }
        QTabBar::tab { background-color: #2b2b2b; padding: 8px 12px; border: 1px solid #3c3f41; }
        QTabBar::tab:selected { background-color: #1e1e1e; border-bottom: none; }
    )");

    MainWindow window;
    window.show();

    return app.exec();
}

#include "main.moc"