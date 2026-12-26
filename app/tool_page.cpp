#include "tool_page.hpp"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QStandardPaths>
#include <QUrl>
#include <windows.h>
#include <wrl.h>
#include <WebView2.h>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace jupiteredit::ui
{
struct ToolPage::Browser
{
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> page;
    ~Browser()
    {
        if (controller)
            controller->Close();
    }
};

ToolPage::ToolPage(QWidget *parent) : QWidget(parent), browser_(std::make_unique<Browser>())
{
    setAttribute(Qt::WA_NativeWindow);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(540, 300);
}
ToolPage::~ToolPage() = default;

void ToolPage::fit()
{
    if (!browser_->controller)
        return;
    RECT bounds{};
    GetClientRect(reinterpret_cast<HWND>(winId()), &bounds);
    browser_->controller->put_Bounds(bounds);
}
void ToolPage::resizeEvent(QResizeEvent *)
{
    fit();
}
void ToolPage::focusInEvent(QFocusEvent *)
{
    if (browser_->controller)
        browser_->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void ToolPage::start(const QString &id, std::function<void(QString)> ready)
{
    const auto profile =
        QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                                 "/TextUtilities")
            .toStdWString();
    const QString url = "https://jupiter.invalid/" + id + ".html?embed=1";
    const QPointer<ToolPage> self(this);
    const auto error = [self, ready](HRESULT hr) {
        if (self)
            ready(QString("Could not open Text Utilities. Check Microsoft Edge WebView2 Runtime (0x%1).")
                      .arg(static_cast<unsigned long>(hr), 8, 16, QChar('0')));
    };
    const auto create = Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [self, ready, url, error](HRESULT hr, ICoreWebView2Environment *env) -> HRESULT {
            if (!self)
                return S_OK;
            if (FAILED(hr) || !env)
            {
                error(hr);
                return S_OK;
            }
            auto init = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [self, ready, url, error](HRESULT status, ICoreWebView2Controller *controller) -> HRESULT {
                    if (!self)
                        return S_OK;
                    if (FAILED(status) || !controller)
                    {
                        error(status);
                        return S_OK;
                    }
                    auto &browser = *self->browser_;
                    browser.controller = controller;
                    controller->get_CoreWebView2(&browser.page);
                    ComPtr<ICoreWebView2_3> mapped;
                    if (!browser.page || FAILED(browser.page.As(&mapped)))
                    {
                        error(E_NOINTERFACE);
                        return S_OK;
                    }
                    const auto folder =
                        QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + "/text-utils")
                            .toStdWString();
                    const HRESULT result = mapped->SetVirtualHostNameToFolderMapping(
                        L"jupiter.invalid", folder.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY);
                    if (FAILED(result))
                    {
                        error(result);
                        return S_OK;
                    }
                    ComPtr<ICoreWebView2Settings> settings;
                    browser.page->get_Settings(&settings);
                    settings->put_AreHostObjectsAllowed(FALSE);
                    settings->put_IsWebMessageEnabled(FALSE);
                    settings->put_AreDevToolsEnabled(FALSE);
                    settings->put_IsStatusBarEnabled(FALSE);
                    EventRegistrationToken token{};
                    browser.page->add_NavigationStarting(
                        Callback<ICoreWebView2NavigationStartingEventHandler>(
                            [url](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *e) -> HRESULT {
                                LPWSTR raw = nullptr;
                                e->get_Uri(&raw);
                                const QString location = QString::fromWCharArray(raw);
                                CoTaskMemFree(raw);
                                if (location.section('#', 0, 0) != url)
                                {
                                    e->put_Cancel(TRUE);
                                    BOOL user = FALSE;
                                    e->get_IsUserInitiated(&user);
                                    QUrl target(location);
                                    if (user && target.scheme() == "https" && target.host() != "jupiter.invalid")
                                        QDesktopServices::openUrl(target);
                                }
                                return S_OK;
                            })
                            .Get(),
                        &token);
                    browser.page->add_NewWindowRequested(
                        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                            [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *e) -> HRESULT {
                                e->put_Handled(TRUE);
                                BOOL user = FALSE;
                                e->get_IsUserInitiated(&user);
                                LPWSTR raw = nullptr;
                                e->get_Uri(&raw);
                                QUrl target(QString::fromWCharArray(raw));
                                CoTaskMemFree(raw);
                                if (user && target.scheme() == "https" && target.host() != "jupiter.invalid")
                                    QDesktopServices::openUrl(target);
                                return S_OK;
                            })
                            .Get(),
                        &token);
                    browser.page->add_NavigationCompleted(
                        Callback<ICoreWebView2NavigationCompletedEventHandler>(
                            [self, ready](ICoreWebView2 *,
                                          ICoreWebView2NavigationCompletedEventArgs *e) -> HRESULT {
                                BOOL ok = FALSE;
                                e->get_IsSuccess(&ok);
                                if (self && ok)
                                    ready({});
                                else if (self)
                                {
                                    COREWEBVIEW2_WEB_ERROR_STATUS reason{};
                                    e->get_WebErrorStatus(&reason);
                                    if (reason != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED)
                                        ready("Could not load this local tool.");
                                }
                                return S_OK;
                            })
                            .Get(),
                        &token);
                    self->fit();
                    controller->put_IsVisible(TRUE);
                    const HRESULT nav = browser.page->Navigate(url.toStdWString().c_str());
                    if (FAILED(nav))
                        error(nav);
                    return S_OK;
                });
            HRESULT r = env->CreateCoreWebView2Controller(reinterpret_cast<HWND>(self->winId()), init.Get());
            if (FAILED(r))
                error(r);
            return S_OK;
        });
    const HRESULT r = CreateCoreWebView2EnvironmentWithOptions(nullptr, profile.c_str(), nullptr, create.Get());
    if (FAILED(r))
        error(r);
}

void ToolPage::evaluate(const QString &code, std::function<void(QJsonValue)> done)
{
    QPointer<ToolPage> self(this);
    if (!browser_->page)
    {
        done({});
        return;
    }
    auto cb =
        Callback<ICoreWebView2ExecuteScriptCompletedHandler>([self, done](HRESULT hr, LPCWSTR response) -> HRESULT {
            if (self)
            {
                const auto array =
                    QJsonDocument::fromJson("[" + QString::fromWCharArray(response).toUtf8() + "]").array();
                const QJsonValue value = SUCCEEDED(hr) && !array.isEmpty() ? array.at(0) : QJsonValue();
                QMetaObject::invokeMethod(self, [done, value] { done(value); }, Qt::QueuedConnection);
            }
            return S_OK;
        });
    if (FAILED(browser_->page->ExecuteScript(code.toStdWString().c_str(), cb.Get())))
        done({});
}
} // namespace jupiteredit::ui
