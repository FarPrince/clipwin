#pragma once

#include <QWidget>

class KCharSelect;
class QComboBox;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QMimeData;
class QTableView;

class SymbolPage : public QWidget
{
    Q_OBJECT

public:
    explicit SymbolPage(QWidget *parent = nullptr);

    void reset();
    void focusSearch();

Q_SIGNALS:
    void picked(QMimeData *data);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void pickCurrent();
    void selectStartingCell();
    void onCellClicked();
    bool handleTableKey(QKeyEvent *key);
    void updateDetails();
    QString currentName() const;

    KCharSelect *m_select;
    QLineEdit *m_search;
    QTableView *m_table;
    QLabel *m_name;
    QLabel *m_details;
    QLabel *m_glyph;
    QComboBox *m_section = nullptr; // Index 0 is KCharSelect's "All".
    bool m_gridActive = false; // The first click moved focus here; the next on the same cell pastes.
    bool m_pickOnClick = false;
    bool m_startingCellSelected = false;
};
