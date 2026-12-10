#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/version.hpp>

jupiteredit::MainViewModel::MainViewModel(QObject* parent)
    : QObject(parent)
    , status_(QStringLiteral("Ready"))
{
    using jupiter::DocumentViewModel;
    connect(&document_, &DocumentViewModel::pathChanged, this, &MainViewModel::windowTitleChanged);
    connect(&document_, &DocumentViewModel::dirtyChanged, this, &MainViewModel::windowTitleChanged);
    connect(&document_, &DocumentViewModel::busyChanged, this, [this](bool busy) {
        if (busy) {
            setStatus(document_.isSaving() ? tr("Saving %1…").arg(document_.displayName()) : tr("Opening…"));
        }
    });
    connect(&document_, &DocumentViewModel::opened, this, [this] {
        setStatus(document_.isLossy()
                ? tr("Opened %1. Some bytes could not be read and were replaced; saving keeps the replacements.")
                      .arg(document_.displayName())
                : tr("Opened %1").arg(document_.displayName()));
    });
    connect(&document_, &DocumentViewModel::saved, this,
        [this] { setStatus(tr("Saved %1").arg(document_.displayName())); });
    connect(&document_, &DocumentViewModel::failed, this, [this](const QString& title, const QString&) {
        setStatus(title);
    });
    connect(&document_, &DocumentViewModel::reset, this, [this] {
        if (!document_.isBusy() && document_.path().isEmpty()) {
            setStatus(QStringLiteral("Ready"));
        }
    });
}

QString jupiteredit::MainViewModel::applicationVersion()
{
    const auto value = jupiteredit::version();
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

QString jupiteredit::MainViewModel::version() const
{
    return applicationVersion();
}

QString jupiteredit::MainViewModel::status() const
{
    return status_;
}

QString jupiteredit::MainViewModel::windowTitle() const
{
    return QStringLiteral("%1%2 - JupiterEdit")
        .arg(document_.isDirty() ? QStringLiteral("*") : QString(), document_.displayName());
}

QString jupiteredit::MainViewModel::caretText(int line, int column)
{
    return tr("Ln %1, Col %2").arg(line).arg(column);
}

void jupiteredit::MainViewModel::setStatus(const QString& status)
{
    if (status_ != status) {
        status_ = status;
        emit statusChanged();
    }
}
