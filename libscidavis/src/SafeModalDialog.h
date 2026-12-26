#ifndef SAFE_MODAL_DIALOG_H
#define SAFE_MODAL_DIALOG_H

#include <QColor>
#include <QColorDialog>
#include <QDialog>
#include <QFileDialog>
#include <QFont>
#include <QFontDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

//! RAII guard for heap-allocated modal widgets parented to WA_DeleteOnClose windows.
//! If the parent destroys the widget during exec(), QPointer clears to nullptr and
//! ~SafeWidgetGuard() becomes a safe no-op instead of double-deleting stack memory.
template <typename T>
struct SafeWidgetGuard
{
    QPointer<T> ptr;
    ~SafeWidgetGuard() { delete ptr.data(); }
};

namespace SafeModal {

inline QMessageBox::StandardButton
messageBox(QMessageBox::Icon icon, QWidget *parent, const QString &title, const QString &text,
           QMessageBox::StandardButtons buttons = QMessageBox::Ok,
           QMessageBox::StandardButton defaultButton = QMessageBox::NoButton)
{
    SafeWidgetGuard<QMessageBox> g{ QPointer<QMessageBox>(
            new QMessageBox(icon, title, text, buttons, parent)) };
    if (!g.ptr)
        return QMessageBox::NoButton;
    if (defaultButton != QMessageBox::NoButton)
        g.ptr->setDefaultButton(defaultButton);
    const int res = g.ptr->exec();
    if (!g.ptr)
        return QMessageBox::Cancel;
    const QMessageBox::StandardButton btn = g.ptr->standardButton(g.ptr->clickedButton());
    if (btn != QMessageBox::NoButton)
        return btn;
    return static_cast<QMessageBox::StandardButton>(res);
}

inline QMessageBox::StandardButton
warning(QWidget *parent, const QString &title, const QString &text,
        QMessageBox::StandardButtons buttons = QMessageBox::Ok,
        QMessageBox::StandardButton defaultButton = QMessageBox::NoButton)
{
    return messageBox(QMessageBox::Warning, parent, title, text, buttons, defaultButton);
}

inline QMessageBox::StandardButton
critical(QWidget *parent, const QString &title, const QString &text,
         QMessageBox::StandardButtons buttons = QMessageBox::Ok,
         QMessageBox::StandardButton defaultButton = QMessageBox::NoButton)
{
    return messageBox(QMessageBox::Critical, parent, title, text, buttons, defaultButton);
}

inline QMessageBox::StandardButton
information(QWidget *parent, const QString &title, const QString &text,
            QMessageBox::StandardButtons buttons = QMessageBox::Ok,
            QMessageBox::StandardButton defaultButton = QMessageBox::NoButton)
{
    return messageBox(QMessageBox::Information, parent, title, text, buttons, defaultButton);
}

inline QMessageBox::StandardButton
question(QWidget *parent, const QString &title, const QString &text,
         QMessageBox::StandardButtons buttons =
                 QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No),
         QMessageBox::StandardButton defaultButton = QMessageBox::NoButton)
{
    return messageBox(QMessageBox::Question, parent, title, text, buttons, defaultButton);
}

inline void about(QWidget *parent, const QString &title, const QString &text)
{
    (void)messageBox(QMessageBox::Information, parent, title, text, QMessageBox::Ok,
                     QMessageBox::Ok);
}

inline QString getText(QWidget *parent, const QString &title, const QString &label,
                       QLineEdit::EchoMode mode = QLineEdit::Normal,
                       const QString &text = QString(), bool *ok = nullptr)
{
    SafeWidgetGuard<QInputDialog> g{ QPointer<QInputDialog>(new QInputDialog(parent)) };
    if (!g.ptr) {
        if (ok)
            *ok = false;
        return QString();
    }
    g.ptr->setWindowTitle(title);
    g.ptr->setLabelText(label);
    g.ptr->setInputMode(QInputDialog::TextInput);
    g.ptr->setTextEchoMode(mode);
    g.ptr->setTextValue(text);
    const int res = g.ptr->exec();
    const bool accepted = (res == QDialog::Accepted) && !g.ptr.isNull();
    if (ok)
        *ok = accepted;
    return accepted ? g.ptr->textValue() : QString();
}

inline int getInt(QWidget *parent, const QString &title, const QString &label, int value = 0,
                  int minValue = -2147483647, int maxValue = 2147483647, int step = 1,
                  bool *ok = nullptr)
{
    SafeWidgetGuard<QInputDialog> g{ QPointer<QInputDialog>(new QInputDialog(parent)) };
    if (!g.ptr) {
        if (ok)
            *ok = false;
        return value;
    }
    g.ptr->setWindowTitle(title);
    g.ptr->setLabelText(label);
    g.ptr->setInputMode(QInputDialog::IntInput);
    g.ptr->setIntRange(minValue, maxValue);
    g.ptr->setIntStep(step);
    g.ptr->setIntValue(value);
    const int res = g.ptr->exec();
    const bool accepted = (res == QDialog::Accepted) && !g.ptr.isNull();
    if (ok)
        *ok = accepted;
    return accepted ? g.ptr->intValue() : value;
}

inline double getDouble(QWidget *parent, const QString &title, const QString &label,
                        double value = 0.0, double minValue = -2147483647.0,
                        double maxValue = 2147483647.0, int decimals = 1, bool *ok = nullptr)
{
    SafeWidgetGuard<QInputDialog> g{ QPointer<QInputDialog>(new QInputDialog(parent)) };
    if (!g.ptr) {
        if (ok)
            *ok = false;
        return value;
    }
    g.ptr->setWindowTitle(title);
    g.ptr->setLabelText(label);
    g.ptr->setInputMode(QInputDialog::DoubleInput);
    g.ptr->setDoubleRange(minValue, maxValue);
    g.ptr->setDoubleDecimals(decimals);
    g.ptr->setDoubleValue(value);
    const int res = g.ptr->exec();
    const bool accepted = (res == QDialog::Accepted) && !g.ptr.isNull();
    if (ok)
        *ok = accepted;
    return accepted ? g.ptr->doubleValue() : value;
}

inline QString getItem(QWidget *parent, const QString &title, const QString &label,
                       const QStringList &items, int current = 0, bool editable = true,
                       bool *ok = nullptr)
{
    SafeWidgetGuard<QInputDialog> g{ QPointer<QInputDialog>(new QInputDialog(parent)) };
    if (!g.ptr) {
        if (ok)
            *ok = false;
        return QString();
    }
    g.ptr->setWindowTitle(title);
    g.ptr->setLabelText(label);
    g.ptr->setInputMode(QInputDialog::TextInput);
    g.ptr->setComboBoxItems(items);
    g.ptr->setComboBoxEditable(editable);
    if (current >= 0 && current < items.size())
        g.ptr->setTextValue(items.at(current));
    const int res = g.ptr->exec();
    const bool accepted = (res == QDialog::Accepted) && !g.ptr.isNull();
    if (ok)
        *ok = accepted;
    return accepted ? g.ptr->textValue() : QString();
}

inline QString getOpenFileName(QWidget *parent, const QString &caption = QString(),
                               const QString &dir = QString(), const QString &filter = QString(),
                               QString *selectedFilter = nullptr,
                               QFileDialog::Options options = QFileDialog::Options())
{
    SafeWidgetGuard<QFileDialog> g{
        QPointer<QFileDialog>(new QFileDialog(parent, caption, dir, filter))
    };
    if (!g.ptr)
        return QString();
    g.ptr->setAcceptMode(QFileDialog::AcceptOpen);
    g.ptr->setFileMode(QFileDialog::ExistingFile);
    g.ptr->setOptions(options);
    if (selectedFilter && !selectedFilter->isEmpty())
        g.ptr->selectNameFilter(*selectedFilter);
    const int res = g.ptr->exec();
    if (!g.ptr || res != QDialog::Accepted)
        return QString();
    if (selectedFilter)
        *selectedFilter = g.ptr->selectedNameFilter();
    const QStringList files = g.ptr->selectedFiles();
    return files.isEmpty() ? QString() : files.first();
}

inline QStringList getOpenFileNames(QWidget *parent, const QString &caption = QString(),
                                    const QString &dir = QString(),
                                    const QString &filter = QString(),
                                    QString *selectedFilter = nullptr,
                                    QFileDialog::Options options = QFileDialog::Options())
{
    SafeWidgetGuard<QFileDialog> g{
        QPointer<QFileDialog>(new QFileDialog(parent, caption, dir, filter))
    };
    if (!g.ptr)
        return QStringList();
    g.ptr->setAcceptMode(QFileDialog::AcceptOpen);
    g.ptr->setFileMode(QFileDialog::ExistingFiles);
    g.ptr->setOptions(options);
    if (selectedFilter && !selectedFilter->isEmpty())
        g.ptr->selectNameFilter(*selectedFilter);
    const int res = g.ptr->exec();
    if (!g.ptr || res != QDialog::Accepted)
        return QStringList();
    if (selectedFilter)
        *selectedFilter = g.ptr->selectedNameFilter();
    return g.ptr->selectedFiles();
}

inline QString getSaveFileName(QWidget *parent, const QString &caption = QString(),
                               const QString &dir = QString(), const QString &filter = QString(),
                               QString *selectedFilter = nullptr,
                               QFileDialog::Options options = QFileDialog::Options())
{
    SafeWidgetGuard<QFileDialog> g{
        QPointer<QFileDialog>(new QFileDialog(parent, caption, dir, filter))
    };
    if (!g.ptr)
        return QString();
    g.ptr->setAcceptMode(QFileDialog::AcceptSave);
    g.ptr->setFileMode(QFileDialog::AnyFile);
    g.ptr->setOptions(options);
    if (selectedFilter && !selectedFilter->isEmpty())
        g.ptr->selectNameFilter(*selectedFilter);
    const int res = g.ptr->exec();
    if (!g.ptr || res != QDialog::Accepted)
        return QString();
    if (selectedFilter)
        *selectedFilter = g.ptr->selectedNameFilter();
    const QStringList files = g.ptr->selectedFiles();
    return files.isEmpty() ? QString() : files.first();
}

inline QString getExistingDirectory(QWidget *parent, const QString &caption = QString(),
                                    const QString &dir = QString(),
                                    QFileDialog::Options options = QFileDialog::ShowDirsOnly)
{
    SafeWidgetGuard<QFileDialog> g{
        QPointer<QFileDialog>(new QFileDialog(parent, caption, dir))
    };
    if (!g.ptr)
        return QString();
    g.ptr->setAcceptMode(QFileDialog::AcceptOpen);
    g.ptr->setFileMode(QFileDialog::Directory);
    g.ptr->setOptions(options);
    const int res = g.ptr->exec();
    if (!g.ptr || res != QDialog::Accepted)
        return QString();
    const QStringList files = g.ptr->selectedFiles();
    return files.isEmpty() ? QString() : files.first();
}

inline QColor getColor(const QColor &initial = Qt::white, QWidget *parent = nullptr,
                       const QString &title = QString(),
                       QColorDialog::ColorDialogOptions options = QColorDialog::ColorDialogOptions())
{
    SafeWidgetGuard<QColorDialog> g{ QPointer<QColorDialog>(new QColorDialog(parent)) };
    if (!g.ptr)
        return QColor();
    if (!title.isEmpty())
        g.ptr->setWindowTitle(title);
    // Options first: without ShowAlphaChannel the dialog drops the opacity of the colour it gets.
    g.ptr->setOptions(options);
    g.ptr->setCurrentColor(initial);
    const int res = g.ptr->exec();
    if (!g.ptr || res != QDialog::Accepted)
        return QColor();
    return g.ptr->selectedColor();
}

inline QFont getFont(bool *ok, const QFont &initial, QWidget *parent = nullptr,
                     const QString &title = QString(),
                     QFontDialog::FontDialogOptions options = QFontDialog::FontDialogOptions())
{
    SafeWidgetGuard<QFontDialog> g{ QPointer<QFontDialog>(new QFontDialog(initial, parent)) };
    if (!g.ptr) {
        if (ok)
            *ok = false;
        return initial;
    }
    if (!title.isEmpty())
        g.ptr->setWindowTitle(title);
    g.ptr->setOptions(options);
    const int res = g.ptr->exec();
    const bool accepted = (res == QDialog::Accepted) && !g.ptr.isNull();
    if (ok)
        *ok = accepted;
    return accepted ? g.ptr->selectedFont() : initial;
}

} // namespace SafeModal

#endif // SAFE_MODAL_DIALOG_H
