#include <jupiteredit/main_view_model.hpp>
#include <jupiteredit/version.hpp>

jupiteredit::MainViewModel::MainViewModel(QObject* parent)
    : QObject(parent)
    , status_(QStringLiteral("Ready"))
{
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

void jupiteredit::MainViewModel::setStatus(const QString& status)
{
    if (status_ != status) {
        status_ = status;
        emit statusChanged();
    }
}
