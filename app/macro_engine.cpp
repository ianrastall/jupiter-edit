#include "macro_engine.hpp"
#include <jupiter/source_editor.hpp>
#include <jupiter/document_view_model.hpp>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPointer>
#include <QProgressDialog>
#include <algorithm>

namespace jupiteredit::ui
{
// Only parameterless, relative editor commands and owned replacement text.
// Never persist Scintilla pointers, window commands or document offsets.
bool recordable(unsigned command)
{
    static constexpr unsigned allowed[]{SCI_REPLACESEL,
                                        SCI_CUT,
                                        SCI_COPY,
                                        SCI_PASTE,
                                        SCI_CLEAR,
                                        SCI_SELECTALL,
                                        SCI_NEWLINE,
                                        SCI_LINEDOWN,
                                        SCI_LINEDOWNEXTEND,
                                        SCI_LINEUP,
                                        SCI_LINEUPEXTEND,
                                        SCI_PARADOWN,
                                        SCI_PARADOWNEXTEND,
                                        SCI_PARAUP,
                                        SCI_PARAUPEXTEND,
                                        SCI_CHARLEFT,
                                        SCI_CHARLEFTEXTEND,
                                        SCI_CHARRIGHT,
                                        SCI_CHARRIGHTEXTEND,
                                        SCI_WORDLEFT,
                                        SCI_WORDLEFTEXTEND,
                                        SCI_WORDRIGHT,
                                        SCI_WORDRIGHTEXTEND,
                                        SCI_WORDPARTLEFT,
                                        SCI_WORDPARTLEFTEXTEND,
                                        SCI_WORDPARTRIGHT,
                                        SCI_WORDPARTRIGHTEXTEND,
                                        SCI_WORDLEFTEND,
                                        SCI_WORDLEFTENDEXTEND,
                                        SCI_WORDRIGHTEND,
                                        SCI_WORDRIGHTENDEXTEND,
                                        SCI_HOME,
                                        SCI_HOMEEXTEND,
                                        SCI_LINEEND,
                                        SCI_LINEENDEXTEND,
                                        SCI_HOMEWRAP,
                                        SCI_HOMEWRAPEXTEND,
                                        SCI_LINEENDWRAP,
                                        SCI_LINEENDWRAPEXTEND,
                                        SCI_DOCUMENTSTART,
                                        SCI_DOCUMENTSTARTEXTEND,
                                        SCI_DOCUMENTEND,
                                        SCI_DOCUMENTENDEXTEND,
                                        SCI_DELETEBACK,
                                        SCI_TAB,
                                        SCI_BACKTAB,
                                        SCI_LINEINDENT,
                                        SCI_LINEDEDENT,
                                        SCI_VCHOME,
                                        SCI_VCHOMEEXTEND,
                                        SCI_VCHOMEWRAP,
                                        SCI_VCHOMEWRAPEXTEND,
                                        SCI_DELLINELEFT,
                                        SCI_DELLINERIGHT,
                                        SCI_DELWORDLEFT,
                                        SCI_DELWORDRIGHT,
                                        SCI_DELWORDRIGHTEND,
                                        SCI_LINECOPY,
                                        SCI_LINECUT,
                                        SCI_LINEDELETE,
                                        SCI_LINETRANSPOSE,
                                        SCI_LINEREVERSE,
                                        SCI_LINEDUPLICATE,
                                        SCI_LOWERCASE,
                                        SCI_UPPERCASE,
                                        SCI_DELETEBACKNOTLINE,
                                        SCI_SELECTIONDUPLICATE,
                                        SCI_COPYALLOWLINE,
                                        SCI_CUTALLOWLINE,
                                        SCI_MOVESELECTEDLINESUP,
                                        SCI_MOVESELECTEDLINESDOWN};
    return std::ranges::find(allowed, command) != std::end(allowed);
}

// Replay in a private editor. Capture its incremental byte edits in execution
// order so cancellation leaves the live buffer alone and Undo covers all runs.
QString replay(jupiter::SourceEditor *editor, const Recording &steps, int count, bool throughEnd, int &runs)
{
    runs = 0;
    if (!editor || !editor->document() || editor->send(SCI_GETREADONLY) || steps.empty())
        return "Select an editable document first.";
    if (editor->send(SCI_GETSELECTIONS) != 1 || editor->send(SCI_SELECTIONISRECTANGLE))
        return "Use one caret or a single ordinary selection to run a macro.";
    QPointer<jupiter::SourceEditor> live(editor);
    QPointer<jupiter::DocumentViewModel> doc(editor->document());
    const auto revision = doc->revision();
    ScintillaEditBase scratch;
    scratch.send(SCI_SETCODEPAGE, SC_CP_UTF8);
    scratch.send(SCI_SETUNDOCOLLECTION, 0);
    scratch.send(SCI_SETMODEVENTMASK, 0);
    scratch.send(SCI_SETTABWIDTH, editor->send(SCI_GETTABWIDTH));
    scratch.send(SCI_SETUSETABS, editor->send(SCI_GETUSETABS));
    scratch.send(SCI_SETINDENT, editor->send(SCI_GETINDENT));
    scratch.send(SCI_SETEOLMODE, editor->send(SCI_GETEOLMODE));
    const auto bytes = doc->text();
    scratch.sends(SCI_APPENDTEXT, bytes.size(), bytes.constData());
    scratch.send(SCI_SETSEL, editor->send(SCI_GETANCHOR), editor->send(SCI_GETCURRENTPOS));
    scratch.send(SCI_CHOOSECARETX);
    std::vector<jupiter::core::Edit> edits;
    qsizetype volume = 0;
    QObject::connect(&scratch, &ScintillaEditBase::modified, &scratch,
                     [&](Scintilla::ModificationFlags type, Scintilla::Position pos, Scintilla::Position len,
                         Scintilla::Position, const QByteArray &text) {
                         const auto flags = static_cast<int>(type);
                         if (flags & SC_MOD_INSERTTEXT)
                             edits.push_back({size_t(pos), 0, text.toStdString()});
                         else if (flags & SC_MOD_DELETETEXT)
                             edits.push_back({size_t(pos), size_t(len), {}});
                         else
                             return;
                         volume += len;
                     });
    scratch.send(SCI_SETMODEVENTMASK, SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT);
    auto row = [&] { return scratch.send(SCI_LINEFROMPOSITION, scratch.send(SCI_GETCURRENTPOS)); };
    QProgressDialog progress("Running macro…", "Cancel", 0, throughEnd ? 0 : count, editor->window());
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    progress.setAutoClose(false);
    progress.setValue(0);
    QElapsedTimer slice;
    slice.start();
    int commands = 0;
    while (throughEnd || runs < count)
    {
        const auto before = row();
        const auto remaining = scratch.send(SCI_GETLINECOUNT) - before;
        for (const auto &step : steps)
        {
            if (++commands > 250000 || volume > 32 * 1024 * 1024 || edits.size() > 100000)
                return "Macro too large. Run fewer repetitions at a time.";
            if (step.command == SCI_REPLACESEL)
                scratch.sends(SCI_REPLACESEL, 0, step.text.constData());
            else
                scratch.send(step.command);
            if (slice.elapsed() >= 75)
            {
                if (!progress.isVisible())
                    progress.show();
                progress.setValue(throughEnd ? 0 : runs);
                QCoreApplication::processEvents();
                if (progress.wasCanceled())
                    return "Macro cancelled.";
                slice.restart();
            }
        }
        ++runs;
        if (throughEnd && (remaining <= 1 || scratch.send(SCI_GETLINECOUNT) - row() >= remaining ||
                           scratch.send(SCI_POSITIONFROMLINE, row()) == scratch.send(SCI_GETLENGTH)))
            break;
    }
    if (volume > 32 * 1024 * 1024 || edits.size() > 100000)
        return "Macro too large. Run fewer repetitions at a time.";
    if (!live || !doc || live->document() != doc || doc->revision() != revision || live->send(SCI_GETREADONLY))
        return "Document changed. Run the macro again.";
    doc->breakTyping();
    if (!edits.empty() && !doc->applyExternalEdits(edits))
        return "Could not apply the macro.";
    live->send(SCI_SETSEL, scratch.send(SCI_GETANCHOR), scratch.send(SCI_GETCURRENTPOS));
    live->send(SCI_CHOOSECARETX);
    live->send(SCI_SCROLLCARET);
    live->setFocus();
    return {};
}
} // namespace jupiteredit::ui
