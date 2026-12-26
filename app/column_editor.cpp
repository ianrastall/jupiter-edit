#include "macro_engine.hpp"
#include <jupiter/document_view_model.hpp>
#include <jupiter/source_editor.hpp>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <algorithm>

namespace jupiteredit::ui
{
QString insertColumn(jupiter::SourceEditor *editor, const ColumnInput &input)
{
    if (!editor || !editor->document() || editor->send(SCI_GETREADONLY))
        return "Select an editable document.";
    auto &e = *editor;
    const bool rectangle = e.send(SCI_SELECTIONISRECTANGLE);
    if (!rectangle && e.send(SCI_GETSELECTIONS) > 1)
    {
        std::vector<jupiter::core::Edit> replacements;
        for (int i = 0; i < e.send(SCI_GETSELECTIONS); ++i)
        {
            const auto start = e.send(SCI_GETSELECTIONNSTART, i);
            replacements.push_back({size_t(start), size_t(e.send(SCI_GETSELECTIONNEND, i) - start), {}});
        }
        std::ranges::sort(replacements, {}, &jupiter::core::Edit::start);
        const search::Counter counter{input.initial, input.increment, 1, input.digits};
        size_t total = 0;
        for (qsizetype i = 0; i < qsizetype(replacements.size()); ++i)
        {
            auto &edit = replacements[i];
            edit.inserted = (input.number ? counter.format(i) : input.text).toStdString();
            total += edit.inserted.size();
            if (total > 32 * 1024 * 1024)
                return "Select fewer matches or enter a shorter value.";
        }
        std::ranges::reverse(replacements);
        e.document()->breakTyping();
        return e.document()->applyExternalEdits(replacements) ? QString{}
                                                              : QString("Could not edit the selections.");
    }
    const auto anchor = e.send(rectangle ? SCI_GETRECTANGULARSELECTIONANCHOR : SCI_GETSELECTIONSTART);
    const auto caret = e.send(rectangle ? SCI_GETRECTANGULARSELECTIONCARET : SCI_GETSELECTIONEND);
    auto first = e.send(SCI_LINEFROMPOSITION, anchor);
    auto last = e.send(SCI_LINEFROMPOSITION, caret);
    auto left = e.send(SCI_GETCOLUMN, anchor);
    auto right = left;
    if (rectangle)
    {
        left += e.send(SCI_GETRECTANGULARSELECTIONANCHORVIRTUALSPACE);
        right = e.send(SCI_GETCOLUMN, caret) + e.send(SCI_GETRECTANGULARSELECTIONCARETVIRTUALSPACE);
        if (first > last)
            std::swap(first, last);
        if (left > right)
            std::swap(left, right);
    }
    else if (anchor == caret)
        last = e.send(SCI_GETLINECOUNT) - 1;
    else if (last > first && caret == e.send(SCI_POSITIONFROMLINE, last))
        --last;
    if (last - first >= 100000)
        return "Select up to 100,000 lines at a time.";
    std::vector<jupiter::core::Edit> edits;
    qsizetype total = 0;
    for (auto line = last; line >= first; --line)
    {
        auto begin = e.send(SCI_FINDCOLUMN, line, left);
        auto end = e.send(SCI_FINDCOLUMN, line, right);
        const auto startCol = e.send(SCI_GETCOLUMN, begin);
        const auto endCol = e.send(SCI_GETCOLUMN, end);
        // If the right edge cuts a tab, keep its remaining cells as spaces.
        sptr_t suffix = 0;
        if (endCol < right && end < e.send(SCI_GETLINEENDPOSITION, line))
        {
            end = e.send(SCI_POSITIONAFTER, end);
            suffix = e.send(SCI_GETCOLUMN, end) - right;
        }
        auto value = input.text;
        if (input.number)
        {
            value = search::Counter{input.initial, input.increment, 1, input.digits}.format(line - first);
        }
        total += left - startCol + suffix + value.toUtf8().size();
        if (total > 32 * 1024 * 1024)
            return "Select fewer lines or enter a shorter value.";
        auto inserted = (QString(left - startCol, ' ') + value + QString(suffix, ' ')).toUtf8();
        edits.push_back({size_t(begin), size_t(end - begin), inserted.toStdString()});
    }
    auto *doc = e.document();
    doc->breakTyping();
    if (!doc->applyExternalEdits(edits))
        return "Could not edit the column.";
    const auto pos = e.send(SCI_FINDCOLUMN, first, left);
    e.send(SCI_SETSEL, pos, pos);
    e.send(SCI_SCROLLCARET);
    return {};
}

void columnDialog(jupiter::SourceEditor *editor)
{
    if (!editor)
        return;
    QDialog dialog(editor->window());
    dialog.setWindowTitle("Column editor");
    QFormLayout form(&dialog);
    form.setContentsMargins(24, 24, 24, 24);
    form.setSpacing(8);
    const bool rectangle = editor->send(SCI_SELECTIONISRECTANGLE);
    const bool multiple = !rectangle && editor->send(SCI_GETSELECTIONS) > 1;
    form.addRow(new QLabel(multiple    ? "Replace each selection in document order."
                           : rectangle ? "Replace the selected rectangle."
                           : editor->send(SCI_GETSELECTIONEMPTY)
                               ? "Insert at this column from the current line to the end."
                               : "Insert at the starting column of the selected lines."));
    QComboBox mode;
    mode.addItems({"Text", "Numbers"});
    QLineEdit text;
    QSpinBox initial, increment, digits;
    for (auto *box : {&initial, &increment})
    {
        box->setRange(-1000000000, 1000000000);
        box->setValue(1);
    }
    digits.setRange(0, 20);
    digits.setSpecialValueText("No padding");
    form.addRow("Insert", &mode);
    form.addRow("Text", &text);
    form.addRow("First number", &initial);
    form.addRow("Increment", &increment);
    form.addRow("Minimum digits", &digits);
    QDialogButtonBox buttons(QDialogButtonBox::Cancel);
    auto *apply = buttons.addButton((rectangle || multiple) ? "Replace" : "Insert", QDialogButtonBox::AcceptRole);
    auto update = [&] {
        const bool number = mode.currentIndex() == 1;
        form.setRowVisible(&text, !number);
        for (auto *box : {&initial, &increment, &digits})
            form.setRowVisible(box, number);
        apply->setEnabled(number || !text.text().isEmpty());
        dialog.adjustSize();
    };
    QObject::connect(&mode, &QComboBox::currentIndexChanged, &dialog, update);
    QObject::connect(&text, &QLineEdit::textChanged, &dialog, update);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    form.addRow(&buttons);
    update();
    text.setFocus();
    QPointer<jupiter::SourceEditor> target(editor);
    if (dialog.exec() != QDialog::Accepted || !target)
        return;
    const auto error = insertColumn(
        target, {text.text(), mode.currentIndex() == 1, initial.value(), increment.value(), digits.value()});
    if (!error.isEmpty())
        QMessageBox::warning(&dialog, "Column editor", error);
}
} // namespace jupiteredit::ui
