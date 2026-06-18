#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QElapsedTimer>
#include <QKeySequence>
#include <QMainWindow>
#include <QPoint>
#include <QTimer>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class QButtonGroup;
class QCloseEvent;
class QEvent;
class QLabel;
class QPushButton;
class QSpinBox;
class QSystemTrayIcon;
class QWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
#else
    bool nativeEvent(const QByteArray &eventType, void *message, long *result) override;
#endif

private:
    void buildInterface();
    void setupTrayIcon();
    void loadSettings();
    void saveSettings() const;
    void updateDisplay();
    void updateControls();
    void toggleTimer();
    void resetTimer();
    void setCountdownMode(bool countdown);
    void hideToTray();
    void restoreFromTray();
    void showHotkeySettings();
    void requestQuit();
    QString registerHotkey();
    void unregisterHotkey();
    qint64 currentElapsedMs() const;
    qint64 countdownDurationMs() const;
    QString formatDuration(qint64 ms) const;
    QIcon createClockIcon() const;

#ifdef Q_OS_WIN
    bool translateHotkey(const QKeySequence &sequence, unsigned int *modifiers, unsigned int *virtualKey) const;
    unsigned int virtualKeyFromQtKey(int key) const;
#endif

    Ui::MainWindow *ui;
    QTimer *m_tickTimer;
    QElapsedTimer m_runClock;
    qint64 m_accumulatedMs;
    bool m_running;
    bool m_countdownMode;
    bool m_quitRequested;
    bool m_hotkeyRegistered;
    bool m_hotkeyEnabled;
    bool m_dragging;
    QPoint m_dragPosition;
    QKeySequence m_hotkeySequence;

    QWidget *m_titleBar;
    QWidget *m_durationWidget;
    QLabel *m_timeLabel;
    QPushButton *m_countUpButton;
    QPushButton *m_countDownButton;
    QSpinBox *m_hourSpin;
    QSpinBox *m_minuteSpin;
    QSpinBox *m_secondSpin;
    QPushButton *m_toggleButton;
    QPushButton *m_resetButton;
    QPushButton *m_minimizeButton;
    QPushButton *m_closeButton;
    QSystemTrayIcon *m_trayIcon;
};
#endif // MAINWINDOW_H
