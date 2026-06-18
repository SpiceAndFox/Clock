#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QAction>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSystemTrayIcon>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif
#endif

namespace {
const int HotkeyId = 0x434c;
const int TickIntervalMs = 200;

enum class IconKind {
    CountUp,
    CountDown,
    Play,
    Pause,
    Reset,
    Minimize,
    Close
};

QIcon makeIcon(IconKind kind, const QColor &color = QColor(42, 51, 66))
{
    QPixmap pixmap(48, 48);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (kind) {
    case IconKind::CountUp:
        painter.drawEllipse(QRectF(9, 9, 30, 30));
        painter.drawLine(QPointF(24, 24), QPointF(24, 15));
        painter.drawLine(QPointF(24, 24), QPointF(31, 28));
        painter.drawLine(QPointF(32, 12), QPointF(40, 12));
        painter.drawLine(QPointF(40, 12), QPointF(40, 20));
        painter.drawLine(QPointF(40, 12), QPointF(32, 20));
        break;
    case IconKind::CountDown:
        painter.drawEllipse(QRectF(9, 9, 30, 30));
        painter.drawLine(QPointF(24, 24), QPointF(24, 15));
        painter.drawLine(QPointF(24, 24), QPointF(18, 28));
        painter.drawLine(QPointF(40, 28), QPointF(40, 36));
        painter.drawLine(QPointF(40, 36), QPointF(32, 36));
        painter.drawLine(QPointF(40, 36), QPointF(32, 28));
        break;
    case IconKind::Play:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        {
            QPolygonF triangle;
            triangle << QPointF(17, 12) << QPointF(17, 36) << QPointF(36, 24);
            painter.drawPolygon(triangle);
        }
        break;
    case IconKind::Pause:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRoundedRect(QRectF(15, 12, 6, 24), 3, 3);
        painter.drawRoundedRect(QRectF(27, 12, 6, 24), 3, 3);
        break;
    case IconKind::Reset:
        painter.drawArc(QRectF(11, 11, 26, 26), 30 * 16, 285 * 16);
        painter.drawLine(QPointF(34, 10), QPointF(39, 10));
        painter.drawLine(QPointF(39, 10), QPointF(39, 15));
        painter.drawLine(QPointF(39, 10), QPointF(33, 16));
        break;
    case IconKind::Minimize:
        painter.drawLine(QPointF(15, 25), QPointF(33, 25));
        break;
    case IconKind::Close:
        painter.drawLine(QPointF(16, 16), QPointF(32, 32));
        painter.drawLine(QPointF(32, 16), QPointF(16, 32));
        break;
    }

    painter.end();
    return QIcon(pixmap);
}
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , m_tickTimer(new QTimer(this))
    , m_accumulatedMs(0)
    , m_running(false)
    , m_countdownMode(false)
    , m_quitRequested(false)
    , m_hotkeyRegistered(false)
    , m_hotkeyEnabled(true)
    , m_dragging(false)
    , m_dragPosition()
    , m_hotkeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+Space")))
    , m_titleBar(nullptr)
    , m_durationWidget(nullptr)
    , m_timeLabel(nullptr)
    , m_countUpButton(nullptr)
    , m_countDownButton(nullptr)
    , m_hourSpin(nullptr)
    , m_minuteSpin(nullptr)
    , m_secondSpin(nullptr)
    , m_toggleButton(nullptr)
    , m_resetButton(nullptr)
    , m_minimizeButton(nullptr)
    , m_closeButton(nullptr)
    , m_trayIcon(nullptr)
{
    ui->setupUi(this);
    buildInterface();
    setupTrayIcon();
    loadSettings();

    connect(m_tickTimer, &QTimer::timeout, this, &MainWindow::updateDisplay);
    connect(m_toggleButton, &QPushButton::clicked, this, &MainWindow::toggleTimer);
    connect(m_resetButton, &QPushButton::clicked, this, &MainWindow::resetTimer);
    connect(m_minimizeButton, &QPushButton::clicked, this, &MainWindow::showMinimized);
    connect(m_closeButton, &QPushButton::clicked, this, &MainWindow::close);
    connect(m_countUpButton, &QPushButton::toggled, this, [this](bool checked) {
        if (checked) {
            setCountdownMode(false);
        }
    });
    connect(m_countDownButton, &QPushButton::toggled, this, [this](bool checked) {
        if (checked) {
            setCountdownMode(true);
        }
    });

    const auto durationChanged = [this](int) {
        if (!m_running && m_countdownMode) {
            m_accumulatedMs = 0;
            updateDisplay();
        }
        saveSettings();
    };
    connect(m_hourSpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, durationChanged);
    connect(m_minuteSpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, durationChanged);
    connect(m_secondSpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, durationChanged);

    updateControls();
    updateDisplay();
}

MainWindow::~MainWindow()
{
    unregisterHotkey();
    delete ui;
}

void MainWindow::buildInterface()
{
    if (ui->menubar) {
        ui->menubar->hide();
    }
    if (ui->statusbar) {
        ui->statusbar->hide();
    }

    const QIcon icon = createClockIcon();
    setWindowTitle(QStringLiteral("Clock"));
    setWindowIcon(icon);
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedSize(304, 218);

    QWidget *panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("panel"));
    setCentralWidget(panel);

    m_titleBar = new QWidget(panel);
    m_titleBar->setObjectName(QStringLiteral("titleBar"));
    m_titleBar->setFixedHeight(30);
    m_titleBar->installEventFilter(this);

    QLabel *titleLabel = new QLabel(QStringLiteral("Clock"), panel);
    titleLabel->setObjectName(QStringLiteral("titleLabel"));
    titleLabel->installEventFilter(this);

    m_minimizeButton = new QPushButton(panel);
    m_minimizeButton->setObjectName(QStringLiteral("windowButton"));
    m_minimizeButton->setIcon(makeIcon(IconKind::Minimize, QColor(86, 97, 112)));
    m_minimizeButton->setIconSize(QSize(16, 16));
    m_minimizeButton->setToolTip(QStringLiteral("最小化"));
    m_minimizeButton->setCursor(Qt::PointingHandCursor);
    m_minimizeButton->setFixedSize(26, 24);

    m_closeButton = new QPushButton(panel);
    m_closeButton->setObjectName(QStringLiteral("closeButton"));
    m_closeButton->setIcon(makeIcon(IconKind::Close, QColor(86, 97, 112)));
    m_closeButton->setIconSize(QSize(16, 16));
    m_closeButton->setToolTip(QStringLiteral("隐藏到托盘"));
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setFixedSize(26, 24);

    QHBoxLayout *headerLayout = new QHBoxLayout(m_titleBar);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(6);
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();
    headerLayout->addWidget(m_minimizeButton);
    headerLayout->addWidget(m_closeButton);

    m_timeLabel = new QLabel(QStringLiteral("00:00:00"), panel);
    m_timeLabel->setObjectName(QStringLiteral("timeLabel"));
    m_timeLabel->setAlignment(Qt::AlignCenter);
    m_timeLabel->setFixedHeight(60);

    m_countUpButton = new QPushButton(panel);
    m_countUpButton->setObjectName(QStringLiteral("countUpButton"));
    m_countUpButton->setCheckable(true);
    m_countUpButton->setIcon(makeIcon(IconKind::CountUp, QColor(24, 99, 84)));
    m_countUpButton->setIconSize(QSize(20, 20));
    m_countUpButton->setToolTip(QStringLiteral("正计时"));
    m_countDownButton = new QPushButton(panel);
    m_countDownButton->setObjectName(QStringLiteral("countDownButton"));
    m_countDownButton->setCheckable(true);
    m_countDownButton->setIcon(makeIcon(IconKind::CountDown, QColor(40, 95, 159)));
    m_countDownButton->setIconSize(QSize(20, 20));
    m_countDownButton->setToolTip(QStringLiteral("倒计时"));

    QButtonGroup *modeGroup = new QButtonGroup(this);
    modeGroup->setExclusive(true);
    modeGroup->addButton(m_countUpButton);
    modeGroup->addButton(m_countDownButton);
    m_countUpButton->setChecked(true);
    m_countUpButton->setCursor(Qt::PointingHandCursor);
    m_countDownButton->setCursor(Qt::PointingHandCursor);
    m_countUpButton->setFixedSize(38, 30);
    m_countDownButton->setFixedSize(38, 30);

    QHBoxLayout *modeLayout = new QHBoxLayout;
    modeLayout->setSpacing(6);
    modeLayout->addStretch();
    modeLayout->addWidget(m_countUpButton);
    modeLayout->addWidget(m_countDownButton);
    modeLayout->addStretch();

    m_toggleButton = new QPushButton(panel);
    m_toggleButton->setObjectName(QStringLiteral("primaryButton"));
    m_toggleButton->setIcon(makeIcon(IconKind::Play, QColor(255, 255, 255)));
    m_toggleButton->setIconSize(QSize(21, 21));
    m_toggleButton->setToolTip(QStringLiteral("开始/暂停"));
    m_toggleButton->setCursor(Qt::PointingHandCursor);
    m_toggleButton->setFixedSize(44, 38);

    m_resetButton = new QPushButton(panel);
    m_resetButton->setObjectName(QStringLiteral("secondaryButton"));
    m_resetButton->setIcon(makeIcon(IconKind::Reset, QColor(47, 56, 71)));
    m_resetButton->setIconSize(QSize(20, 20));
    m_resetButton->setToolTip(QStringLiteral("重置"));
    m_resetButton->setCursor(Qt::PointingHandCursor);
    m_resetButton->setFixedSize(38, 38);

    QHBoxLayout *buttonLayout = new QHBoxLayout;
    buttonLayout->setSpacing(8);
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_toggleButton);
    buttonLayout->addWidget(m_resetButton);
    buttonLayout->addStretch();

    m_durationWidget = new QWidget(panel);
    m_durationWidget->setObjectName(QStringLiteral("durationPanel"));
    m_durationWidget->setFixedHeight(50);

    m_hourSpin = new QSpinBox(m_durationWidget);
    m_hourSpin->setRange(0, 99);
    m_hourSpin->setObjectName(QStringLiteral("durationSpin"));
    m_hourSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_hourSpin->setAlignment(Qt::AlignCenter);
    m_hourSpin->setAccelerated(true);
    m_hourSpin->setFixedSize(54, 32);
    m_minuteSpin = new QSpinBox(m_durationWidget);
    m_minuteSpin->setRange(0, 59);
    m_minuteSpin->setObjectName(QStringLiteral("durationSpin"));
    m_minuteSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_minuteSpin->setAlignment(Qt::AlignCenter);
    m_minuteSpin->setAccelerated(true);
    m_minuteSpin->setFixedSize(54, 32);
    m_secondSpin = new QSpinBox(m_durationWidget);
    m_secondSpin->setRange(0, 59);
    m_secondSpin->setObjectName(QStringLiteral("durationSpin"));
    m_secondSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_secondSpin->setAlignment(Qt::AlignCenter);
    m_secondSpin->setAccelerated(true);
    m_secondSpin->setFixedSize(54, 32);
    m_minuteSpin->setValue(5);
    QLabel *firstColon = new QLabel(QStringLiteral(":"), m_durationWidget);
    firstColon->setObjectName(QStringLiteral("durationColon"));
    firstColon->setAlignment(Qt::AlignCenter);
    QLabel *secondColon = new QLabel(QStringLiteral(":"), m_durationWidget);
    secondColon->setObjectName(QStringLiteral("durationColon"));
    secondColon->setAlignment(Qt::AlignCenter);

    QHBoxLayout *durationLayout = new QHBoxLayout(m_durationWidget);
    durationLayout->setContentsMargins(10, 9, 10, 9);
    durationLayout->setSpacing(5);
    durationLayout->addStretch();
    durationLayout->addWidget(m_hourSpin);
    durationLayout->addWidget(firstColon);
    durationLayout->addWidget(m_minuteSpin);
    durationLayout->addWidget(secondColon);
    durationLayout->addWidget(m_secondSpin);
    durationLayout->addStretch();
    m_durationWidget->setVisible(false);

    QVBoxLayout *mainLayout = new QVBoxLayout(panel);
    mainLayout->setContentsMargins(14, 8, 14, 12);
    mainLayout->setSpacing(7);
    mainLayout->addWidget(m_titleBar);
    mainLayout->addWidget(m_timeLabel);
    mainLayout->addLayout(modeLayout);
    mainLayout->addLayout(buttonLayout);
    mainLayout->addWidget(m_durationWidget);
    mainLayout->addStretch();

    setStyleSheet(QStringLiteral(
        "QMainWindow { background: transparent; }"
        "QWidget#panel {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #f4f7fb);"
        "  border: 1px solid #e8edf3;"
        "  border-radius: 20px;"
        "}"
        "QWidget#titleBar { background: transparent; border: none; }"
        "QLabel#titleLabel { color: #252b36; font-size: 14px; font-weight: 700; }"
        "QLabel#timeLabel { color: #151b26; font-size: 34px; font-weight: 800; letter-spacing: 0px; }"
        "QLabel#fieldLabel { color: #626b79; font-size: 12px; font-weight: 600; }"
        "QLabel#durationColon { color: #667085; font-size: 18px; font-weight: 800; }"
        "QWidget#durationPanel {"
        "  background: rgba(255, 255, 255, 175);"
        "  border: 1px solid #e3eaf2;"
        "  border-radius: 17px;"
        "}"
        "QPushButton { border: none; border-radius: 12px; font-size: 13px; font-weight: 700; }"
        "QPushButton#countUpButton, QPushButton#countDownButton {"
        "  border: 1px solid #dfe6ef; border-radius: 12px; background: rgba(255, 255, 255, 190);"
        "}"
        "QPushButton#countUpButton:checked { background: #e8f8f4; border-color: #8bd2c1; }"
        "QPushButton#countDownButton:checked { background: #eef5ff; border-color: #96bdf3; }"
        "QPushButton#countUpButton:hover, QPushButton#countDownButton:hover { background: #f7fafc; }"
        "QPushButton#primaryButton { background: #2f7df6; color: white; border-radius: 15px; }"
        "QPushButton#primaryButton:hover { background: #256fe0; }"
        "QPushButton#secondaryButton { background: #e9eef5; color: #2f3847; border-radius: 14px; }"
        "QPushButton#secondaryButton:hover { background: #dfe6ef; }"
        "QPushButton#windowButton, QPushButton#closeButton {"
        "  background: transparent; color: #566170; border-radius: 9px;"
        "}"
        "QPushButton#windowButton:hover { background: #edf2f8; color: #1f2937; }"
        "QPushButton#closeButton:hover { background: #ffe8ea; color: #c03745; }"
        "QSpinBox#durationSpin {"
        "  border: 1px solid #d9e3ef; border-radius: 13px;"
        "  padding: 3px 6px;"
        "  background: #ffffff; color: #263142;"
        "  font-size: 13px; font-weight: 700;"
        "}"
        "QSpinBox#durationSpin:hover { border-color: #c6d7eb; }"
        "QSpinBox#durationSpin:focus { border-color: #8ab8f4; }"
        "QSpinBox#durationSpin::up-button, QSpinBox#durationSpin::down-button { width: 0px; height: 0px; border: none; }"
        "QSpinBox#durationSpin::up-arrow, QSpinBox#durationSpin::down-arrow { width: 0px; height: 0px; }"
        "QSpinBox#durationSpin:disabled { background: #f1f4f8; color: #9aa4b2; }"
        "QKeySequenceEdit {"
        "  border: 1px solid #dfe6ef; border-radius: 11px; padding: 3px 7px;"
        "  background: rgba(255, 255, 255, 210); color: #2f3847;"
        "}"
        "QCheckBox { color: #626b79; font-size: 13px; font-weight: 600; }"
        "QCheckBox::indicator { width: 16px; height: 16px; }"
    ));
}

void MainWindow::setupTrayIcon()
{
    m_trayIcon = new QSystemTrayIcon(createClockIcon(), this);
    m_trayIcon->setToolTip(QStringLiteral("Clock"));

    QMenu *trayMenu = new QMenu(this);
    QAction *restoreAction = trayMenu->addAction(QStringLiteral("显示"));
    QAction *hotkeyAction = trayMenu->addAction(QStringLiteral("热键设置"));
    trayMenu->addSeparator();
    QAction *quitAction = trayMenu->addAction(QStringLiteral("退出"));
    connect(restoreAction, &QAction::triggered, this, &MainWindow::restoreFromTray);
    connect(hotkeyAction, &QAction::triggered, this, &MainWindow::showHotkeySettings);
    connect(quitAction, &QAction::triggered, this, &MainWindow::requestQuit);

    m_trayIcon->setContextMenu(trayMenu);
    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            restoreFromTray();
        }
    });

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_trayIcon->show();
    }
}

void MainWindow::loadSettings()
{
    QSettings settings;
    const QSignalBlocker blockModeUp(m_countUpButton);
    const QSignalBlocker blockModeDown(m_countDownButton);
    const QSignalBlocker blockHour(m_hourSpin);
    const QSignalBlocker blockMinute(m_minuteSpin);
    const QSignalBlocker blockSecond(m_secondSpin);

    m_countdownMode = settings.value(QStringLiteral("timer/countdownMode"), false).toBool();
    m_countUpButton->setChecked(!m_countdownMode);
    m_countDownButton->setChecked(m_countdownMode);
    m_hourSpin->setValue(settings.value(QStringLiteral("timer/hours"), 0).toInt());
    m_minuteSpin->setValue(settings.value(QStringLiteral("timer/minutes"), 5).toInt());
    m_secondSpin->setValue(settings.value(QStringLiteral("timer/seconds"), 0).toInt());
    m_hotkeyEnabled = settings.value(QStringLiteral("hotkey/enabled"), true).toBool();
    m_hotkeySequence = QKeySequence(settings.value(QStringLiteral("hotkey/sequence"), QStringLiteral("Ctrl+Alt+Space")).toString());

    registerHotkey();
}

void MainWindow::saveSettings() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("timer/countdownMode"), m_countdownMode);
    settings.setValue(QStringLiteral("timer/hours"), m_hourSpin->value());
    settings.setValue(QStringLiteral("timer/minutes"), m_minuteSpin->value());
    settings.setValue(QStringLiteral("timer/seconds"), m_secondSpin->value());
    settings.setValue(QStringLiteral("hotkey/enabled"), m_hotkeyEnabled);
    settings.setValue(QStringLiteral("hotkey/sequence"), m_hotkeySequence.toString(QKeySequence::PortableText));
}

void MainWindow::updateDisplay()
{
    const qint64 elapsedMs = currentElapsedMs();

    if (m_countdownMode) {
        const qint64 durationMs = countdownDurationMs();
        if (m_running && durationMs > 0 && elapsedMs >= durationMs) {
            m_accumulatedMs = durationMs;
            m_running = false;
            m_tickTimer->stop();
            updateControls();
        }

        const qint64 remainingMs = qMax<qint64>(0, durationMs - currentElapsedMs());
        const qint64 displayMs = ((remainingMs + 999) / 1000) * 1000;
        m_timeLabel->setText(formatDuration(displayMs));
        return;
    }

    m_timeLabel->setText(formatDuration(elapsedMs));
}

void MainWindow::updateControls()
{
    m_toggleButton->setIcon(makeIcon(m_running ? IconKind::Pause : IconKind::Play, QColor(255, 255, 255)));
    m_countUpButton->setEnabled(!m_running);
    m_countDownButton->setEnabled(!m_running);
    if (m_durationWidget) {
        m_durationWidget->setVisible(m_countdownMode);
    }
    setFixedSize(304, m_countdownMode ? 272 : 218);

    const bool allowCountdownEdit = !m_running && m_countdownMode;
    m_hourSpin->setEnabled(allowCountdownEdit);
    m_minuteSpin->setEnabled(allowCountdownEdit);
    m_secondSpin->setEnabled(allowCountdownEdit);
}

void MainWindow::toggleTimer()
{
    if (m_running) {
        m_accumulatedMs = currentElapsedMs();
        m_running = false;
        m_tickTimer->stop();
        updateControls();
        updateDisplay();
        return;
    }

    if (m_countdownMode) {
        const qint64 durationMs = countdownDurationMs();
        if (durationMs <= 0) {
            m_minuteSpin->setFocus();
            return;
        }
        if (m_accumulatedMs >= durationMs) {
            m_accumulatedMs = 0;
        }
    }

    m_runClock.restart();
    m_running = true;
    m_tickTimer->start(TickIntervalMs);
    updateControls();
    updateDisplay();
}

void MainWindow::resetTimer()
{
    m_running = false;
    m_accumulatedMs = 0;
    m_tickTimer->stop();
    updateControls();
    updateDisplay();
}

void MainWindow::setCountdownMode(bool countdown)
{
    if (m_countdownMode == countdown) {
        updateControls();
        updateDisplay();
        return;
    }

    m_countdownMode = countdown;
    m_countUpButton->setChecked(!countdown);
    m_countDownButton->setChecked(countdown);
    resetTimer();
    saveSettings();
}

void MainWindow::hideToTray()
{
    if (m_trayIcon && m_trayIcon->isVisible()) {
        hide();
    } else {
        showMinimized();
    }
}

void MainWindow::restoreFromTray()
{
    showNormal();
    raise();
    activateWindow();
}

void MainWindow::showHotkeySettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Clock 热键"));
    dialog.setWindowIcon(createClockIcon());
    dialog.setModal(true);
    dialog.setFixedSize(304, 164);

    QCheckBox *enabledCheck = new QCheckBox(QStringLiteral("启用热键"), &dialog);
    enabledCheck->setChecked(m_hotkeyEnabled);

    QKeySequenceEdit *hotkeyEdit = new QKeySequenceEdit(&dialog);
    hotkeyEdit->setKeySequence(m_hotkeySequence);
    hotkeyEdit->setFixedHeight(32);

    QLabel *statusLabel = new QLabel(&dialog);
    statusLabel->setObjectName(QStringLiteral("dialogStatusLabel"));
    statusLabel->setAlignment(Qt::AlignCenter);
    statusLabel->setMinimumHeight(18);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("保存"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));

    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    layout->addWidget(enabledCheck);
    layout->addWidget(hotkeyEdit);
    layout->addWidget(statusLabel);
    layout->addWidget(buttons);

    dialog.setStyleSheet(QStringLiteral(
        "QDialog { background: #f7f9fc; }"
        "QCheckBox { color: #344052; font-size: 13px; font-weight: 600; }"
        "QKeySequenceEdit {"
        "  border: 1px solid #dfe6ef; border-radius: 11px; padding: 4px 8px;"
        "  background: #ffffff; color: #2f3847;"
        "}"
        "QLabel#dialogStatusLabel { color: #667085; font-size: 12px; }"
        "QPushButton { border: none; border-radius: 9px; padding: 7px 16px; background: #e9eef5; color: #2f3847; }"
        "QPushButton:hover { background: #dfe6ef; }"
    ));

    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [&]() {
        const bool proposedEnabled = enabledCheck->isChecked();
        const QKeySequence proposedSequence = hotkeyEdit->keySequence();

        if (proposedEnabled && proposedSequence.isEmpty()) {
            statusLabel->setText(QStringLiteral("请先录入热键"));
            return;
        }

#ifdef Q_OS_WIN
        unsigned int modifiers = 0;
        unsigned int virtualKey = 0;
        if (proposedEnabled && !translateHotkey(proposedSequence, &modifiers, &virtualKey)) {
            statusLabel->setText(QStringLiteral("只支持单个组合键或 F 功能键"));
            return;
        }
#endif

        const bool previousEnabled = m_hotkeyEnabled;
        const QKeySequence previousSequence = m_hotkeySequence;
        m_hotkeyEnabled = proposedEnabled;
        m_hotkeySequence = proposedSequence;
        const QString result = registerHotkey();
        statusLabel->setText(result);
        if (!m_hotkeyEnabled || m_hotkeyRegistered) {
            dialog.accept();
        } else {
            m_hotkeyEnabled = previousEnabled;
            m_hotkeySequence = previousSequence;
            registerHotkey();
        }
    });

    dialog.exec();
}

void MainWindow::requestQuit()
{
    m_quitRequested = true;
    unregisterHotkey();
    if (m_trayIcon) {
        m_trayIcon->hide();
    }
    qApp->quit();
}

QString MainWindow::registerHotkey()
{
    unregisterHotkey();
    saveSettings();

    if (!m_hotkeyEnabled) {
        return QStringLiteral("热键已关闭");
    }

    const QKeySequence sequence = m_hotkeySequence;
    if (sequence.isEmpty()) {
        return QStringLiteral("未设置热键");
    }

#ifdef Q_OS_WIN
    unsigned int modifiers = 0;
    unsigned int virtualKey = 0;
    if (!translateHotkey(sequence, &modifiers, &virtualKey)) {
        return QStringLiteral("只支持单个组合键或 F 功能键");
    }

    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (::RegisterHotKey(hwnd, HotkeyId, modifiers, virtualKey)) {
        m_hotkeyRegistered = true;
        return QStringLiteral("热键已启用");
    } else {
        return QStringLiteral("热键被占用或注册失败");
    }
#else
    return QStringLiteral("全局热键仅在 Windows 生效");
#endif
}

void MainWindow::unregisterHotkey()
{
#ifdef Q_OS_WIN
    if (m_hotkeyRegistered) {
        ::UnregisterHotKey(reinterpret_cast<HWND>(winId()), HotkeyId);
        m_hotkeyRegistered = false;
    }
#endif
}

qint64 MainWindow::currentElapsedMs() const
{
    if (!m_running) {
        return m_accumulatedMs;
    }
    return m_accumulatedMs + m_runClock.elapsed();
}

qint64 MainWindow::countdownDurationMs() const
{
    const qint64 seconds = m_hourSpin->value() * 3600LL
            + m_minuteSpin->value() * 60LL
            + m_secondSpin->value();
    return seconds * 1000LL;
}

QString MainWindow::formatDuration(qint64 ms) const
{
    const qint64 totalSeconds = qMax<qint64>(0, ms / 1000);
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    return QStringLiteral("%1:%2:%3")
            .arg(hours, 2, 10, QLatin1Char('0'))
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
}

QIcon MainWindow::createClockIcon() const
{
    QIcon icon;
    icon.addFile(QStringLiteral(":/icons/icons/anime-16x16.ico"), QSize(16, 16));
    icon.addFile(QStringLiteral(":/icons/icons/anime-32x32.ico"), QSize(32, 32));
    icon.addFile(QStringLiteral(":/icons/icons/anime-64x64.ico"), QSize(64, 64));
    icon.addFile(QStringLiteral(":/icons/icons/anime.png"));
    return icon;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_quitRequested || !m_trayIcon || !m_trayIcon->isVisible()) {
        unregisterHotkey();
        event->accept();
        qApp->quit();
        return;
    }

    hideToTray();
    event->ignore();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    const bool titleArea = watched == m_titleBar || watched->objectName() == QStringLiteral("titleLabel");
    if (!titleArea) {
        return QMainWindow::eventFilter(watched, event);
    }

    if (event->type() == QEvent::MouseButtonPress) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            const QPoint globalPos = mouseEvent->globalPosition().toPoint();
#else
            const QPoint globalPos = mouseEvent->globalPos();
#endif
            m_dragging = true;
            m_dragPosition = globalPos - frameGeometry().topLeft();
            event->accept();
            return true;
        }
    }

    if (event->type() == QEvent::MouseMove) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        if (m_dragging && (mouseEvent->buttons() & Qt::LeftButton)) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            const QPoint globalPos = mouseEvent->globalPosition().toPoint();
#else
            const QPoint globalPos = mouseEvent->globalPos();
#endif
            move(globalPos - m_dragPosition);
            event->accept();
            return true;
        }
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        m_dragging = false;
        event->accept();
        return true;
    }

    return QMainWindow::eventFilter(watched, event);
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
#else
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, long *result)
#endif
{
    Q_UNUSED(eventType)
#ifdef Q_OS_WIN
    MSG *msg = static_cast<MSG *>(message);
    if (msg && msg->message == WM_HOTKEY && static_cast<int>(msg->wParam) == HotkeyId) {
        toggleTimer();
        if (result) {
            *result = 0;
        }
        return true;
    }
#else
    Q_UNUSED(message)
    Q_UNUSED(result)
#endif
    return false;
}

#ifdef Q_OS_WIN
bool MainWindow::translateHotkey(const QKeySequence &sequence, unsigned int *modifiers, unsigned int *virtualKey) const
{
    if (sequence.isEmpty() || sequence.count() != 1 || !modifiers || !virtualKey) {
        return false;
    }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const int combined = sequence[0].toCombined();
#else
    const int combined = sequence[0];
#endif
    const int key = combined & ~Qt::KeyboardModifierMask;
    const Qt::KeyboardModifiers qtModifiers = Qt::KeyboardModifiers(combined & Qt::KeyboardModifierMask);

    unsigned int nativeModifiers = MOD_NOREPEAT;
    if (qtModifiers.testFlag(Qt::ControlModifier)) {
        nativeModifiers |= MOD_CONTROL;
    }
    if (qtModifiers.testFlag(Qt::AltModifier)) {
        nativeModifiers |= MOD_ALT;
    }
    if (qtModifiers.testFlag(Qt::ShiftModifier)) {
        nativeModifiers |= MOD_SHIFT;
    }
    if (qtModifiers.testFlag(Qt::MetaModifier)) {
        nativeModifiers |= MOD_WIN;
    }

    const unsigned int vk = virtualKeyFromQtKey(key);
    const bool functionKey = key >= Qt::Key_F1 && key <= Qt::Key_F24;
    const bool hasModifier = (nativeModifiers & (MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN)) != 0;
    if (vk == 0 || (!hasModifier && !functionKey)) {
        return false;
    }

    *modifiers = nativeModifiers;
    *virtualKey = vk;
    return true;
}

unsigned int MainWindow::virtualKeyFromQtKey(int key) const
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return static_cast<unsigned int>(key);
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return static_cast<unsigned int>(key);
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        return VK_F1 + static_cast<unsigned int>(key - Qt::Key_F1);
    }

    switch (key) {
    case Qt::Key_Space:
        return VK_SPACE;
    case Qt::Key_Tab:
        return VK_TAB;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return VK_RETURN;
    case Qt::Key_Escape:
        return VK_ESCAPE;
    case Qt::Key_Backspace:
        return VK_BACK;
    case Qt::Key_Insert:
        return VK_INSERT;
    case Qt::Key_Delete:
        return VK_DELETE;
    case Qt::Key_Home:
        return VK_HOME;
    case Qt::Key_End:
        return VK_END;
    case Qt::Key_PageUp:
        return VK_PRIOR;
    case Qt::Key_PageDown:
        return VK_NEXT;
    case Qt::Key_Left:
        return VK_LEFT;
    case Qt::Key_Right:
        return VK_RIGHT;
    case Qt::Key_Up:
        return VK_UP;
    case Qt::Key_Down:
        return VK_DOWN;
    default:
        return 0;
    }
}
#endif
