/***************************************************************************
    File                 : CodeEdit.h
    Project              : SciDAVis
    Description          : The code editor of notes / scripts (QScintilla): line numbers,
                           invisible characters, several cursors, run buttons and cells
 ***************************************************************************/
#ifndef CODEEDIT_H
#define CODEEDIT_H

#include "ScriptingEnv.h"
#include "Script.h"

#include <Qsci/qsciscintilla.h>

class QAction;
class QMenu;
class QsciLexer;

/*!\brief Editor of a note: edits and runs code.
 *
 * What a note is, is told by its name (see setNoteName): "x.py" is a Python script, "x.md" a Markdown
 * note (nothing to run), anything else is code of the scripting language of the program.
 * The look (font, line numbers, invisible characters, wrapping) is one for all editors.
 */
class CodeEdit : public QsciScintilla, public scripted
{
    Q_OBJECT

public:
    enum Kind { Plain, Python, Markdown, Text };

    CodeEdit(ScriptingEnv *env, QWidget *parent = nullptr, const QString &name = QString());

    // ---- the look, shared by all editors (saved in the settings by the application) ----
    static QFont editorFont();
    static void setEditorFont(const QFont &f);
    static bool lineNumbersOn();
    static void setLineNumbersOn(bool on);
    static bool whitespaceOn();
    static void setWhitespaceOn(bool on);
    static bool wrapOn();
    static void setWrapOn(bool on);

    //! The name of the note (the extension decides the kind)
    void setNoteName(const QString &name);
    Kind kind() const { return d_kind; }
    //! Markdown and Text are not run
    bool isCode() const { return d_kind == Plain || d_kind == Python; }
    //! A note whose name does not tell the kind: a text, not formulas
    void setTextOnly(bool on);
    //! What the code is when the program runs it: "Python" for "x.py", else the language of the program
    QString language() const { return d_kind == Python ? QStringLiteral("Python") : scriptEnv->objectName(); }
    //! A Python script stays pure code: what it prints goes to outputText(). In other notes the results
    //! are written below the lines, as "#> ..."
    bool outputApart() const { return d_kind == Python; }
    //! A tint of the background that tells an auto-executing note
    void setAutoexecTint(bool on);

    // ---- running in the kernel of the IPython console ----
    //! Run the code there instead of in the script of the note; its output arrives later
    void setConsoleRun(bool on);
    bool consoleRun() const { return d_in_console; }
    //! Text printed by the run \a id, wherever its note is now (called by the application)
    static void consoleOutput(int id, const QString &text);
    static void consoleFinished(int id, bool ok);

    // ---- QTextEdit-like helpers used by Note ----
    QString toPlainText() const { return text(); }
    void insertPlainText(const QString &s);
    void setContext(QObject *context) { myScript->setContext(context); }

    void customEvent(QEvent *) override;

public slots:
    void execute();
    //! Run the cell (the text between two "# %%" lines; all text if there are none) with the cursor.
    void executeCell();
    //! Run the cell and move the cursor to the next one.
    void executeCellAndAdvance();
    //! Send the selection, or else the cell, to the IPython console.
    void sendToIPython();
    bool executeAll();
    void evaluate();
    void print();
    void exportPDF(const QString &fileName);
    QString exportASCII(const QString &file = {});
    QString importASCII(const QString &file = {});
    void insertFunction(const QString &);
    void insertFunction(QAction *action);
    void scriptPrint(const QString &);
    void toggleComment();
    void moveLinesUp();
    void moveLinesDown();
    void duplicateLines();
    void chooseFont();

    //! The commands of the note, for the context menu and for the search of commands
    void fillMenu(QMenu &menu);

signals:
    //! Code that should be run in the IPython console (the application connects this).
    void ipythonRequested(const QString &code);
    //! Code that the kernel of the console should run for the note; answered with consoleOutput()
    void consoleRunRequested(int id, const QString &code);
    void consoleRunsChanged(int count);
    //! language() may be another one: the note was renamed, or the program got another language
    void languageChanged();
    //! The whole note is run again
    void outputCleared();
    //! \a firstLine: where the code of this run begins (from 0)
    void outputText(const QString &text, bool error, int firstLine);
    //! Show the find bar (the note has it), with the replace row or without.
    void findRequested(bool replace);

protected:
    void contextMenuEvent(QContextMenuEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void changeEvent(QEvent *e) override;

private slots:
    void insertErrorMsg(const QString &message);
    void onModified(int pos, int type, const char *text, int len, int linesAdded, int line);
    void updateLineNumberWidth();

private:
    void applyLook();
    void applyTheme();
    void setupLexer();
    bool isPythonEnv() const;
    //! The text is Python: by its name, by the language of the program or as it runs in the console
    bool isPythonCode() const;
    //! Another language for the code of the note
    void useEnv(ScriptingEnv *env);
    //! "x.py" runs with Python, other notes with the language of the program. Python is started when
    //! it is needed; false (and a message below the line \a last) if there is none
    bool chooseEnv(int last);
    // positions are bytes of the UTF-8 text, as in Scintilla
    int lineStart(int line) const;
    int lineEnd(int line) const;
    //! First and last line of the code to run now: the selection, or else the current line.
    void selectedLines(int *first, int *last) const;
    QString textOfLines(int first, int last) const;
    bool isCellMarker(int line) const;
    //! The lines of the cell around \a line; \a next is the marker line that ends it (-1: none).
    void cellLines(int line, int *first, int *last, int *next = nullptr) const;
    void clearCellOutput(int first, int last);
    void runLines(int first, int last, bool cell = false);
    //! Each line is a formula (muParser): its value goes below it, in place of the old one. Ends at a mistake
    bool runFormulas(int first, int last);
    void markLines(int first, int last, bool ok);
    void insertAtPrint(const QString &s);
    void runInConsole(int first, int last);

    //! A run in the console that has not ended; the text can be edited meanwhile
    struct ConsoleRun
    {
        int id;
        int pos; //!< where its output goes (bytes), moved by the edits before it
        QList<int> markers; //!< handles of the markers at its lines
        bool lineStart = true;
        int lines = 0;
        bool apart = false; //!< the output does not go into the text
        int first = 0; //!< the first line of the code
    };
    QList<ConsoleRun> d_runs;
    bool d_in_console = false;
    Kind d_kind = Plain;
    bool d_text_only = false; //!< chosen by the user, for names without an extension
    bool d_cell_run = false;
    bool d_line_start = true;
    bool d_error = false;
    bool d_needs_newline = false;
    bool d_autoexec_tint = false;
    bool d_changing = false;
    int d_first_line = 0; //!< of the code that is run
    int d_print_pos = 0; //!< where output of a run is inserted (bytes)
    Script *myScript = nullptr;
    QMenu *functionsMenu = nullptr;
    int d_marker_ok = 0, d_marker_err = 0, d_marker_run = 0;
};

#endif
