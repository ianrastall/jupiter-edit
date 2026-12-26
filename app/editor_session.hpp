#pragma once
#include <jupiteredit/session_store.hpp>
#include <jupiter/workspace_view_model.hpp>
#include <QTimer>
#include <QFuture>
#include <functional>

namespace jupiter
{
class DocumentTabs;
}

namespace jupiteredit::ui
{
class MainWindow;
class EditorSession final : public QObject
{
  public:
    EditorSession(MainWindow *window, jupiter::WorkspaceViewModel &workspace, jupiter::DocumentTabs *tabs,
                  QString directory, bool remember);
    void begin(QStringList paths);
    void activate(QStringList paths);
    void finish();
    void toggle(bool remember);
    bool restoring() const
    {
        return restoring_;
    }
    bool closing() const
    {
        return closing_;
    }
    bool enabled() const
    {
        return remember_ && !blocked_;
    }
    bool writing() const
    {
        return writing_ || clearPending_;
    }
    void checkpoint();
    QString name(jupiter::DocumentViewModel *doc) const;
    void label(jupiter::DocumentViewModel *doc);
    void rememberClosed(int index);
    QStringList closedNames() const;
    void reopen(int index = 0);
    void saveNamed(QString name);
    void loadNamed(QString name);
    void deleteNamed(QString name);
    QStringList names() const;
    bool namedBusy() const
    {
        return namedBusy_;
    }
    static bool customized(jupiter::DocumentViewModel *doc);
    std::function<void()> onClose;
    std::function<void(QString)> onError;
    std::function<void(QString)> status;

  private:
    using Doc = jupiter::DocumentViewModel;
    struct Track
    {
        int number = 0;
        QString recovered;
        QFuture<QByteArray> base;
        quint64 version = 0;
        QString id;
        QByteArray text;
    };
    void watch(Doc *doc);
    session::Tab captureTab(int index);
    bool capture(session::Snapshot &snapshot, QByteArray &signature, bool fresh);
    void appendTabs(session::Snapshot snapshot);
    QString namedPath(const QString &name) const;
    QList<session::Tab> closed_;
    bool namedBusy_ = false;
    void restore(session::Snapshot state);
    void restoreTab(Doc *doc, session::Tab tab);
    void settle(Doc *doc, const session::Tab &tab, bool detached = false);
    void restored();
    void sendFiles();
    void save();

    MainWindow *window_;
    jupiter::WorkspaceViewModel &workspace_;
    jupiter::DocumentTabs *tabs_;
    QString directory_;
    QHash<Doc *, Track> tracked_;
    QTimer timer_;
    QStringList pending_;
    QStringList warnings_;
    int remaining_ = 0;
    int active_ = 0;
    int nextNumber_ = 0;
    bool remember_ = true;
    bool restoring_ = true;
    bool closing_ = false;
    bool writing_ = false;
    bool blocked_ = false;
    bool checkpointPending_ = false;
    bool clearPending_ = false;
    bool warned_ = false;
    QByteArray signature_;
};
} // namespace jupiteredit::ui
