#pragma once
#include <QWidget>
#include <QJsonValue>
#include <functional>
#include <memory>

namespace jupiteredit::ui
{
class ToolPage final : public QWidget
{
  public:
    explicit ToolPage(QWidget *parent);
    ~ToolPage() override;
    void start(const QString &id, std::function<void(QString)> ready);
    void evaluate(const QString &code, std::function<void(QJsonValue)> done);

  protected:
    void resizeEvent(QResizeEvent *) override;
    void focusInEvent(QFocusEvent *) override;

  private:
    struct Browser;
    std::unique_ptr<Browser> browser_;
    void fit();
};
} // namespace jupiteredit::ui
