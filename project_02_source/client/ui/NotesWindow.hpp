#pragma once

#include <QWidget>
#include <QJsonObject>
#include <QStringList>
#include <functional>

class QAction;
class QMenu;
class QLabel;
class QLineEdit;
class QComboBox;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QProgressBar;

namespace sn {
class ApiClient;
class NoteTransfer;

class NotesWindow : public QWidget {
public:
    NotesWindow(ApiClient& api, QString vault, QString username, std::function<void()> closed, QWidget* parent);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void reload();
    void upload();
    void uploadPaths(const QStringList& paths);
    void uploadPath(const QString& path);
    void writeNote();
    NoteTransfer* prepareUpload();
    void download();
    void preview();
    void removeNote();
    void editMetadata(bool changeFolder);
    void showOverview();
    void showSecurity();
    void showActivity();
    void showDetails();
    QMenu* createNotesMenu(QPushButton& owner, QLabel& title);
    QMenu* createAdvancedMenu(QPushButton& owner);
    void refreshFilters();
    void applyFilters();
    void restoreNote();
    void purgeNote();
    void track(NoteTransfer* transfer);
    void setBusy(bool busy);
    QByteArray privateKey() const;
    QListWidgetItem* selectedItem() const;
    QJsonObject selected() const;

    ApiClient& api_;
    QString vault_;
    std::function<void()> closed_;
    QListWidget* notes_;
    QLineEdit* search_;
    QComboBox* folders_;
    QComboBox* order_;
    QLabel* status_;
    QPushButton* upload_;
    QPushButton* write_;
    QPushButton* download_;
    QPushButton* preview_;
    QPushButton* remove_;
    QAction* trash_;
    QPushButton* options_;
    QPushButton* advanced_;
    QPushButton* purge_;
    QPushButton* cancel_;
    QPushButton* logout_;
    QProgressBar* progress_;
    NoteTransfer* transfer_ = nullptr;
    bool showingTrash_ = false;
    QStringList uploadQueue_;
    bool busy_ = false;
};
}
