#pragma once
#include <QByteArray>
#include <QList>
#include <QString>

namespace jupiter
{
class SourceEditor;
}
namespace jupiteredit::ui
{
struct MacroStep
{
    unsigned command;
    QByteArray text;
};
using Recording = QList<MacroStep>;
bool recordable(unsigned command);
QString replay(jupiter::SourceEditor *editor, const Recording &steps, int count, bool throughEnd, int &runs);
struct ColumnInput
{
    QString text;
    bool number = false;
    int initial = 1;
    int increment = 1;
    int digits = 0;
};
QString insertColumn(jupiter::SourceEditor *editor, const ColumnInput &input);
void columnDialog(jupiter::SourceEditor *editor);
} // namespace jupiteredit::ui
