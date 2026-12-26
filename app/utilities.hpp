#pragma once
#include <jupiteredit/text_target.hpp>
#include <QJsonArray>
#include <QDialog>
class QMenuBar;
class QMenu;
namespace jupiter
{
class SourceEditor;
}
namespace jupiteredit::ui
{
class ToolPage;
class Utilities final : public QObject
{
  public:
    Utilities(QWidget *parent, jupiter::WorkspaceViewModel &workspace,
              std::function<jupiter::SourceEditor *()> current);
    void menus(QMenuBar *bar);
    void openTool(const QString &id);
    void quick(const QString &operation);
    void checkHost(std::function<void(bool)> complete);

  private:
    QWidget *window_;
    jupiter::WorkspaceViewModel &workspace_;
    std::function<jupiter::SourceEditor *()> current_;
    QJsonArray tools_;
    QString last_;
    void choose();
    bool usable();
    TextTarget snapshot(bool lines = false);
};
} // namespace jupiteredit::ui
