#include "utilities.hpp"
#include "tool_page.hpp"
#include <jupiter/source_editor.hpp>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace jupiteredit::ui
{
namespace
{
QString quote(const QString &value)
{
    const QByteArray a = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(a.mid(1, a.size() - 2));
}
QString scope(const TextTarget &target)
{
    return QString("%1   ·   %2   ·   %3 bytes")
        .arg(target.document->displayName(), target.selection ? "Selection" : "Whole document")
        .arg(QLocale().toString(target.original.size()));
}
QPlainTextEdit *preview(QVBoxLayout *layout, const QString &value)
{
    auto *text = new QPlainTextEdit;
    text->setReadOnly(true);
    text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    text->setPlainText(value.size() > 120000 ? value.left(120000) + "\n… Preview truncated" : value);
    layout->addWidget(text, 1);
    return text;
}
} // namespace

Utilities::Utilities(QWidget *parent, jupiter::WorkspaceViewModel &workspace,
                     std::function<jupiter::SourceEditor *()> current)
    : QObject(parent), window_(parent), workspace_(workspace), current_(std::move(current))
{
    QFile file(QCoreApplication::applicationDirPath() + "/text-utils/catalogue.json");
    if (file.open(QIODevice::ReadOnly))
        tools_ = QJsonDocument::fromJson(file.readAll()).array();
    tools_.prepend(QJsonObject{{"name", "Recipes and workspace"},
                               {"id", "editor"},
                               {"category", "write"},
                               {"description", "Chain transformations, compare tabs and save reusable recipes."}});
}

void Utilities::menus(QMenuBar *bar)
{
    auto *transformMenu = bar->addMenu(tr("&Transform"));
    transformMenu->addAction(tr("Preview transformation…"), QKeySequence("Ctrl+Shift+T"), this,
                             [this] { quick("Trim each line"); });
    auto *repeat =
        transformMenu->addAction(tr("Repeat last transformation"), QKeySequence("Ctrl+Alt+T"), this, [this] {
            if (!last_.isEmpty() && usable())
            {
                const auto target = snapshot(transforms().indexOf(last_) >= 13);
                const auto name = last_;
                auto *watcher = new QFutureWatcher<QString>(this);
                connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, target] {
                    const auto error = target.commit(workspace_, watcher->result(), Destination::Replace);
                    watcher->deleteLater();
                    if (!error.isEmpty())
                        QMessageBox::information(window_, "Transform", error);
                });
                watcher->setFuture(QtConcurrent::run([target, name] { return transform(target.input(), name); }));
            }
        });
    connect(transformMenu, &QMenu::aboutToShow, this, [this, repeat] { repeat->setEnabled(!last_.isEmpty()); });
    transformMenu->addSeparator();
    auto *cases = transformMenu->addMenu("Case and quotes");
    auto *lines = transformMenu->addMenu("Lines and spaces");
    auto *codes = transformMenu->addMenu("Encode and decode");
    const auto names = transforms();
    for (int i = 0; i < names.size(); ++i)
    {
        auto *menu = i < 9 ? cases : i < 13 ? codes : lines;
        auto name = names[i];
        menu->addAction(name + "…", this, [this, name] { quick(name); });
    }
    transformMenu->addAction("Recipes…", this, [this] { openTool("editor"); });
    auto *menu = bar->addMenu(tr("Text &Utilities"));
    menu->addAction(tr("Search all tools…"), QKeySequence("Ctrl+Shift+P"), this, &Utilities::choose);
    menu->addSeparator();
    for (QString group : {"Write", "Convert", "Inspect", "Design"})
    {
        auto *part = menu->addMenu(group);
        for (const auto &entry : tools_)
        {
            auto tool = entry.toObject();
            if (tool["category"].toString() != group.toLower())
                continue;
            auto *action = part->addAction(tool["name"].toString() + "…", this,
                                           [this, tool] { openTool(tool["id"].toString()); });
            action->setStatusTip(tool["description"].toString());
        }
    }
}

bool Utilities::usable()
{
    auto *e = current_();
    if (!e || !e->document() || e->document()->isBusy())
        return false;
    if (e->send(SCI_GETSELECTIONS) > 1)
    {
        QMessageBox::information(window_, "Text Utilities", "Select one continuous range to use a tool.");
        return false;
    }
    return true;
}

TextTarget Utilities::snapshot(bool lines)
{
    auto *e = current_();
    return TextTarget::capture(e->document(), e->selection(), static_cast<std::size_t>(e->send(SCI_GETCURRENTPOS)),
                               lines);
}

void Utilities::choose()
{
    QDialog dlg(window_);
    dlg.setWindowTitle("Text Utilities — Jupiter");
    dlg.resize(560, 530);
    auto *v = new QVBoxLayout(&dlg);
    auto *query = new QLineEdit;
    query->setPlaceholderText("Search tools by name or purpose");
    v->addWidget(query);
    auto *list = new QListWidget;
    v->addWidget(list, 1);
    auto *hint = new QLabel;
    hint->setWordWrap(true);
    hint->setMinimumHeight(52);
    v->addWidget(hint);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel);
    v->addWidget(buttons);
    auto refresh = [=, this] {
        list->clear();
        for (const auto &item : tools_)
        {
            auto t = item.toObject();
            if (!(t["name"].toString() + " " + t["description"].toString())
                     .contains(query->text(), Qt::CaseInsensitive))
                continue;
            auto *row = new QListWidgetItem(t["name"].toString(), list);
            row->setData(Qt::UserRole, t);
        }
        list->setCurrentRow(0);
        buttons->button(QDialogButtonBox::Open)->setEnabled(list->count() > 0);
    };
    connect(list, &QListWidget::currentItemChanged, &dlg, [=](QListWidgetItem *row) {
        hint->setText(row ? row->data(Qt::UserRole).toJsonObject()["description"].toString() : QString());
    });
    connect(query, &QLineEdit::textChanged, &dlg, refresh);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(list, &QListWidget::itemActivated, &dlg, &QDialog::accept);
    refresh();
    if (dlg.exec() && list->currentItem())
        openTool(list->currentItem()->data(Qt::UserRole).toJsonObject()["id"].toString());
}

void Utilities::quick(const QString &operation)
{
    if (!usable())
        return;
    QDialog dialog(window_);
    dialog.setWindowTitle("Transform — Jupiter");
    dialog.resize(720, 520);
    auto *v = new QVBoxLayout(&dialog);
    auto *choice = new QComboBox;
    choice->addItems(transforms());
    choice->setCurrentText(operation);
    v->addWidget(choice);
    auto *status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    v->addWidget(status);
    auto *text = preview(v, {});
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *apply = buttons->addButton("Apply", QDialogButtonBox::AcceptRole);
    auto *tab = buttons->addButton("New tab", QDialogButtonBox::ActionRole);
    auto *copy = buttons->addButton("Copy", QDialogButtonBox::ActionRole);
    v->addWidget(buttons);
    TextTarget target{};
    QString output;
    int serial = 0;
    auto update = [&] {
        const int token = ++serial;
        target = snapshot(choice->currentIndex() >= 13);
        status->setText(scope(target) + "    Computing preview…");
        apply->setEnabled(false);
        tab->setEnabled(false);
        copy->setEnabled(false);
        auto *watcher = new QFutureWatcher<QString>(&dialog);
        connect(watcher, &QFutureWatcher<QString>::finished, &dialog, [&, watcher, token] {
            watcher->deleteLater();
            if (token != serial)
                return;
            output = watcher->result();
            const bool changed = output != target.input();
            text->setPlainText(output.size() > 120000 ? output.left(120000) + "\n… Preview truncated" : output);
            status->setText(
                scope(target) +
                (changed ? QString(" → %1 characters").arg(QLocale().toString(output.size())) : "    No change"));
            apply->setEnabled(changed);
            tab->setEnabled(!output.isEmpty());
            copy->setEnabled(!output.isEmpty());
        });
        watcher->setFuture(QtConcurrent::run(
            [source = target, name = choice->currentText()] { return transform(source.input(), name); }));
    };
    connect(choice, &QComboBox::currentIndexChanged, &dialog, update);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(copy, &QPushButton::clicked, &dialog, [&] { QApplication::clipboard()->setText(output); });
    const auto finish = [&](Destination where) {
        const auto error = target.commit(workspace_, output, where);
        if (!error.isEmpty())
        {
            status->setText(error);
            return;
        }
        last_ = choice->currentText();
        dialog.accept();
    };
    connect(apply, &QPushButton::clicked, &dialog, [&] { finish(Destination::Replace); });
    connect(tab, &QPushButton::clicked, &dialog, [&] { finish(Destination::NewTab); });
    update();
    dialog.exec();
}

void Utilities::openTool(const QString &id)
{
    if (!usable())
        return;
    QJsonObject tool;
    for (const auto &entry : tools_)
        if (entry.toObject()["id"].toString() == id)
            tool = entry.toObject();
    if (tool.isEmpty())
        return;
    const auto target = snapshot(id == "line-operations");
    QDialog dialog(window_, Qt::Window | Qt::WindowMaximizeButtonHint | Qt::WindowCloseButtonHint);
    dialog.setObjectName("utilityDialog");
    dialog.setWindowTitle(tool["name"].toString() + " — Jupiter");
    dialog.resize(1120, 790);
    auto *v = new QVBoxLayout(&dialog);
    auto *top = new QHBoxLayout;
    auto *source = new QLabel(scope(target));
    source->setTextFormat(Qt::PlainText);
    top->addWidget(source, 1);
    auto *inputs = new QComboBox;
    inputs->setMaximumWidth(245);
    top->addWidget(inputs);
    auto *send = new QPushButton("Send text");
    send->setEnabled(false);
    top->addWidget(send);
    v->addLayout(top);
    auto *page = new ToolPage(&dialog);
    v->addWidget(page, 1);
    auto *status = new QLabel("Opening local tool…");
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    v->addWidget(status);
    status->setObjectName("transferStatus");
    auto *bottom = new QHBoxLayout;
    auto *outputs = new QComboBox;
    outputs->setMaximumWidth(300);
    bottom->addWidget(outputs, 1);
    bottom->addStretch();
    auto *copy = new QPushButton("Copy");
    auto *insert = new QPushButton("Insert at caret");
    auto *tab = new QPushButton("New tab");
    tab->setObjectName("resultTab");
    auto *apply = new QPushButton(target.selection ? "Replace selection" : "Replace document");
    auto *close = new QPushButton("Close");
    for (auto *b : {copy, insert, tab, apply, close})
    {
        b->setAutoDefault(false);
        bottom->addWidget(b);
    }
    v->addLayout(bottom);
    const auto enable = [=](bool on) {
        for (auto *b : {copy, insert, tab, apply})
            b->setEnabled(on);
    };
    enable(false);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    auto push = [=] {
        if (inputs->currentIndex() < 0)
            return;
        if (target.original.size() > 10000000)
        {
            status->setText("Select a smaller range to send up to 10 MB to this tool.");
            return;
        }
        const auto script = "window.jupiterTool.send(" + QString::number(inputs->currentIndex()) + "," +
                            quote(target.input()) + ")";
        page->evaluate(script, [status](QJsonValue ok) {
            status->setText(ok.toBool() ? "Text sent. Changes stay in the tool until you use a result."
                                        : "Could not send text to this field.");
        });
    };
    connect(send, &QPushButton::clicked, &dialog, push);
    const auto read = [&, page](int action) {
        enable(false);
        const QString script = QString("window.jupiterTool.result(%1)").arg(outputs->currentIndex());
        page->evaluate(script, [&, action](QJsonValue value) {
            enable(true);
            if (!value.isString() || value.toString().isEmpty())
            {
                status->setText("There is no result in that field yet.");
                return;
            }
            const auto result = value.toString();
            if (action == 0)
            {
                QApplication::clipboard()->setText(result);
                status->setText("Copied.");
                return;
            }
            if (action == 3)
            {
                QDialog confirm(&dialog);
                confirm.setWindowTitle("Preview replacement — Jupiter");
                confirm.resize(740, 520);
                auto *layout = new QVBoxLayout(&confirm);
                auto *what = new QLabel(scope(target) + " → " + QLocale().toString(result.size()) + " characters");
                what->setTextFormat(Qt::PlainText);
                layout->addWidget(what);
                preview(layout, result);
                auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
                buttons->addButton("Apply", QDialogButtonBox::AcceptRole);
                layout->addWidget(buttons);
                connect(buttons, &QDialogButtonBox::accepted, &confirm, &QDialog::accept);
                connect(buttons, &QDialogButtonBox::rejected, &confirm, &QDialog::reject);
                if (!confirm.exec())
                    return;
            }
            const auto error = target.commit(workspace_, result,
                                             action == 1   ? Destination::Insert
                                             : action == 2 ? Destination::NewTab
                                                           : Destination::Replace);
            if (!error.isEmpty())
                status->setText(error);
            else
                dialog.accept();
        });
    };
    connect(copy, &QPushButton::clicked, &dialog, [&] { read(0); });
    connect(insert, &QPushButton::clicked, &dialog, [&] { read(1); });
    connect(tab, &QPushButton::clicked, &dialog, [&] { read(2); });
    connect(apply, &QPushButton::clicked, &dialog, [&] { read(3); });
    auto *refresh = new QTimer(&dialog);
    refresh->setInterval(650);
    auto describe = [=] {
        page->evaluate("window.jupiterTool?.describe()", [=](QJsonValue value) {
            auto info = value.toObject();
            if (info["id"].toString() != id || (id == "editor" && info["inputs"].toArray().isEmpty()))
            {
                status->setText("Waiting for the tool to finish loading…");
                if (!refresh->isActive())
                    refresh->start();
                return;
            }
            const auto setFields = [](QComboBox *box, QJsonArray items) {
                QStringList names;
                for (const auto &item : items)
                    names << item.toString();
                if (names == box->property("names").toStringList())
                    return;
                const auto old = box->currentText();
                box->clear();
                box->addItems(names);
                box->setCurrentText(old);
                box->setProperty("names", names);
            };
            setFields(inputs, info["inputs"].toArray());
            setFields(outputs, info["outputs"].toArray());
            send->setEnabled(inputs->count() > 0);
            inputs->setVisible(inputs->count() > 1);
            send->setVisible(inputs->count() > 0);
            outputs->setVisible(outputs->count() > 1);
            enable(outputs->count() > 0);
            if (!page->property("initialTransfer").toBool())
            {
                page->setProperty("initialTransfer", true);
                status->setText("Use the tool, then choose how to bring its result back to Jupiter.");
                refresh->start();
                if (!target.original.isEmpty() && inputs->count() && id != "grateful-dead-archive" &&
                    id != "xml-sitemap-generator" && id != "font-chooser" && id != "text-to-speech")
                    push();
            }
        });
    };
    connect(refresh, &QTimer::timeout, &dialog, describe);
    QTimer::singleShot(0, page, [=] {
        page->start(id, [=](QString error) {
            if (!error.isEmpty())
                status->setText(error);
            else
                describe();
        });
    });
    dialog.exec();
}
} // namespace jupiteredit::ui

void jupiteredit::ui::Utilities::checkHost(std::function<void(bool)> complete)
{
    if (tools_.size() != 35 || !workspace_.current()->isUntouched())
    {
        complete(false);
        return;
    }
    const jupiter::core::Edit seed{0, 0, "Jupiter α"};
    if (!workspace_.current()->applyExternalEdits({&seed, 1}))
    {
        complete(false);
        return;
    }
    QTimer monitor;
    monitor.setInterval(120);
    connect(&monitor, &QTimer::timeout, this, [this, &monitor] {
        auto *dlg = window_->findChild<QDialog *>("utilityDialog");
        if (!dlg)
            return;
        auto *status = dlg->findChild<QLabel *>("transferStatus");
        auto *tab = dlg->findChild<QPushButton *>("resultTab");
        if (status && status->text().startsWith("Text sent.") && tab && tab->isEnabled())
        {
            monitor.stop();
            tab->click();
        }
    });
    monitor.start();
    openTool("case-converter");
    complete(workspace_.count() == 2 && workspace_.current()->text() == "JUPITER Α" &&
             workspace_.document(0)->text() == "Jupiter α");
}
