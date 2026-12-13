#include "MainWindow.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScreen>
#include <QTabBar>
#include <QScrollArea>
#include <QTabWidget>
#include <QTime>
#include <QVBoxLayout>

#include "Theme.h"

namespace {
QPushButton* makeButton(const QString& text, const char* role = "") {
    QPushButton* button = new QPushButton(text);
    button->setProperty("role", role);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QLabel* makeLabel(const QString& text, const char* objectName) {
    QLabel* label = new QLabel(text);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);   // names are shown literally
    return label;
}

// NoButtons shrinks the inner QLineEdit to 1 px under Fusion + QSS; hide buttons in QSS instead.
QSpinBox* makeSpinBox(int max, int value = 0, const QString& suffix = QString()) {
    QSpinBox* spin = new QSpinBox;
    spin->setRange(0, max);
    spin->setValue(value);
    if (!suffix.isEmpty()) spin->setSuffix(suffix);
    if (QLineEdit* inner = spin->findChild<QLineEdit*>())
        inner->setTextMargins(9, 0, 9, 0);
    return spin;
}

int comboId(const QComboBox* combo) {
    return combo->currentIndex() < 0 ? -1 : combo->currentData().toInt();
}

void setComboId(QComboBox* combo, int id) {
    const int row = combo->findData(id);
    if (row >= 0) combo->setCurrentIndex(row);
}
}

// ============================================================ Toast

Toast::Toast(QWidget* parent) : QLabel(parent) {
    setWordWrap(true);
    setTextFormat(Qt::PlainText);
    setAlignment(Qt::AlignCenter);
    setAttribute(Qt::WA_TransparentForMouseEvents);

    effect = new QGraphicsOpacityEffect(this);
    setGraphicsEffect(effect);

    fade = new QPropertyAnimation(effect, "opacity", this);
    fade->setDuration(280);
    slide = new QPropertyAnimation(this, "pos", this);
    slide->setDuration(320);
    slide->setEasingCurve(QEasingCurve::OutBack);

    hideTimer.setSingleShot(true);
    connect(&hideTimer, &QTimer::timeout, this, [this]() {
        fade->stop();
        fade->setStartValue(effect->opacity());
        fade->setEndValue(0.0);
        fade->start();
    });
    connect(fade, &QPropertyAnimation::finished, this, [this]() {
        if (effect->opacity() < 0.01) hide();
    });
    hide();
}

void Toast::showMessage(const QString& message, ToastKind kind) {
    const char* color = "#38BDF8";
    if (kind == ToastKind::Success) color = "#10B981";
    if (kind == ToastKind::Warning) color = "#F59E0B";
    if (kind == ToastKind::Error) color = "#EF4444";

    setStyleSheet(QString("background:#13233F; color:#F4F9FF; border:2px solid %1;"
                          "border-radius:10px; padding:8px 14px; font-weight:600;").arg(color));
    setText(message);

    const int width = qMin(420, parentWidget()->width() - 30);
    setFixedWidth(width);
    setFixedHeight(qMax(44, heightForWidth(width)));

    const int x = (parentWidget()->width() - width) / 2;
    fade->stop();
    slide->stop();
    show();
    raise();
    slide->setStartValue(QPoint(x, 14));
    slide->setEndValue(QPoint(x, 40));
    slide->start();
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->start();
    hideTimer.start(2800);
}

// ============================================================ construction

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("Campus Navigation System - CF216");
    // 1360x800 is the intended layout, but the window must still fit screens
    // that are smaller or run at 125%/150% scaling, otherwise the right column
    // ends up off-screen.
    const QScreen* scr = screen();
    const QRect available = scr ? scr->availableGeometry() : QRect(0, 0, 1360, 800);
    resize(qMin(1360, available.width() - 20), qMin(800, available.height() - 40));

    backdrop = new Backdrop;
    backdrop->setObjectName("central");
    setCentralWidget(backdrop);

    canvas = new CampusCanvas(&graph);
    toast = new Toast(canvas);

    QTabWidget* tabs = new QTabWidget;
    tabs->addTab(buildBuildingsTab(), "Buildings");
    tabs->addTab(buildPathsTab(), "Paths");
    tabs->addTab(buildRouteTab(), "Route (BFS)");
    tabs->setDocumentMode(true);
    tabs->findChild<QTabBar*>()->setDrawBase(false);
    // new page fades in; the effect is removed afterwards to keep painting cheap
    connect(tabs, &QTabWidget::currentChanged, this, [tabs](int) {
        QWidget* page = tabs->currentWidget();
        QGraphicsOpacityEffect* effect = new QGraphicsOpacityEffect(page);
        page->setGraphicsEffect(effect);
        QPropertyAnimation* fade = new QPropertyAnimation(effect, "opacity", effect);
        fade->setDuration(260);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        QObject::connect(fade, &QPropertyAnimation::finished, page,
                         [page]() { page->setGraphicsEffect(nullptr); });
        fade->start();
    });

    GlowPanel* main = new GlowPanel(backdrop);
    main->setFixedWidth(330);
    QVBoxLayout* mainLayout = new QVBoxLayout(main);
    mainLayout->setContentsMargins(17, 15, 17, 15);
    mainLayout->addWidget(makeLabel("Campus Navigation", "appTitle"));
    statsLabel = makeLabel("", "muted");
    mainLayout->addWidget(statsLabel);
    mainLayout->addWidget(tabs, 1);

    QHBoxLayout* root = new QHBoxLayout(backdrop);
    root->setContentsMargins(5, 5, 5, 5);
    root->setSpacing(4);
    root->addWidget(main);
    root->addWidget(canvas, 1);
    root->addWidget(buildRightColumn());

    applyStyle();

    connect(canvas, &CampusCanvas::buildingSelected, this, &MainWindow::selectBuilding);
    connect(canvas, &CampusCanvas::bfsStepped, this,
            [this](const QString& description, const QString& queueText) {
                stepLabel->setText(description);
                queueLabel->setText("Queue (front first): " + queueText);
            });
    connect(canvas, &CampusCanvas::bfsFinished, this, &MainWindow::showRouteResult);
    connect(canvas, &CampusCanvas::bfsCleared, this, [this]() {
        stepLabel->setText("Choose two buildings and run BFS.");
        queueLabel->clear();
        resultLabel->clear();
        resultLabel->hide();
    });

    seedCampus();
}

QWidget* MainWindow::buildBuildingsTab() {
    QWidget* page = new QWidget;
    QVBoxLayout* layout = new QVBoxLayout(page);

    idSpin = makeSpinBox(9999);             // 0 is rejected by the graph
    nameEdit = new QLineEdit;
    nameEdit->setMaxLength(40);
    nameEdit->setPlaceholderText("e.g. Medical Centre");

    QFormLayout* form = new QFormLayout;
    form->addRow("ID", idSpin);
    form->addRow("Name", nameEdit);
    layout->addLayout(form);

    QPushButton* add = makeButton("Add", "primary");
    QPushButton* update = makeButton("Update");
    QPushButton* remove = makeButton("Delete", "danger");
    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(update);
    buttons->addWidget(remove);
    layout->addLayout(buttons);

    searchEdit = new QLineEdit;
    searchEdit->setPlaceholderText("Search by ID or name");
    QPushButton* search = makeButton("Find");
    QHBoxLayout* searchRow = new QHBoxLayout;
    searchRow->addWidget(searchEdit, 1);
    searchRow->addWidget(search);
    layout->addLayout(searchRow);

    layout->addWidget(makeLabel("All buildings (array order)", "muted"));
    buildingList = new ModernList(RowStyle::Building);
    layout->addWidget(buildingList, 1);

    connect(add, &QPushButton::clicked, this, &MainWindow::addBuilding);
    connect(update, &QPushButton::clicked, this, &MainWindow::updateBuilding);
    connect(remove, &QPushButton::clicked, this, &MainWindow::deleteBuilding);
    connect(search, &QPushButton::clicked, this, &MainWindow::searchBuilding);
    connect(searchEdit, &QLineEdit::returnPressed, this, &MainWindow::searchBuilding);
    connect(searchEdit, &QLineEdit::textChanged, this, [this]() { searchStart = 0; });
    connect(buildingList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        selectBuilding(item->data(Qt::UserRole).toInt());
    });
    return page;
}

QWidget* MainWindow::buildPathsTab() {
    QWidget* page = new QWidget;
    QVBoxLayout* layout = new QVBoxLayout(page);

    fromCombo = new QComboBox;
    toCombo = new QComboBox;
    distanceSpin = makeSpinBox(MAX_DISTANCE, 100, " m");
    oneWayCheck = new QCheckBox("One-way (From -> To only)");

    QFormLayout* form = new QFormLayout;
    form->addRow("From", fromCombo);
    form->addRow("To", toCombo);
    form->addRow("Distance", distanceSpin);
    layout->addLayout(form);
    layout->addWidget(oneWayCheck);

    QPushButton* add = makeButton("Add / update", "primary");
    QPushButton* remove = makeButton("Delete", "danger");
    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(remove);
    layout->addLayout(buttons);

    layout->addWidget(makeLabel("All directed edges (click to load)", "muted"));
    pathList = new ModernList(RowStyle::Path);
    layout->addWidget(pathList, 1);

    connect(add, &QPushButton::clicked, this, &MainWindow::addPath);
    connect(remove, &QPushButton::clicked, this, &MainWindow::deletePath);
    connect(pathList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        const int from = item->data(Qt::UserRole).toInt();
        const int to = item->data(Qt::UserRole + 1).toInt();
        const int src = graph.findBuildingIndexById(from);
        const int dest = graph.findBuildingIndexById(to);
        const EdgeNode* edge = graph.findEdge(src, dest);
        if (edge == nullptr) return;
        setComboId(fromCombo, from);
        setComboId(toCombo, to);
        distanceSpin->setValue(edge->distance);
        const EdgeNode* back = graph.findEdge(dest, src);
        oneWayCheck->setChecked(back == nullptr || back->distance != edge->distance);
    });
    return page;
}

QWidget* MainWindow::buildRouteTab() {
    QWidget* content = new QWidget;
    QVBoxLayout* layout = new QVBoxLayout(content);

    startCombo = new QComboBox;
    endCombo = new QComboBox;
    speedSlider = new QSlider(Qt::Horizontal);
    speedSlider->setRange(1, 10);
    speedSlider->setValue(5);

    QFormLayout* form = new QFormLayout;
    form->addRow("Start", startCombo);
    form->addRow("Destination", endCombo);
    form->addRow("Speed", speedSlider);
    layout->addLayout(form);

    QPushButton* run = makeButton("Find route", "primary");
    QPushButton* reset = makeButton("Reset");
    QHBoxLayout* buttons = new QHBoxLayout;
    buttons->addWidget(run);
    buttons->addWidget(reset);
    layout->addLayout(buttons);

    layout->addWidget(makeLabel("BFS finds the FEWEST PATHS, not the shortest distance.", "muted"));
    stepLabel = makeLabel("Choose two buildings and run BFS.", "card");
    queueLabel = makeLabel("", "muted");
    resultLabel = makeLabel("", "card");
    resultLabel->hide();
    layout->addWidget(stepLabel);
    layout->addWidget(queueLabel);
    layout->addWidget(resultLabel);
    layout->addStretch(1);

    connect(run, &QPushButton::clicked, this, &MainWindow::runBfs);
    connect(reset, &QPushButton::clicked, this, [this]() { canvas->clearBfs(); });
    connect(speedSlider, &QSlider::valueChanged, this, [this](int value) {
        canvas->setStepInterval(1200 - value * 100);
    });

    QScrollArea* scroll = new QScrollArea;    // long routes stay reachable
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    return scroll;
}

QWidget* MainWindow::buildRightColumn() {
    QWidget* column = new QWidget;
    column->setFixedWidth(290);
    QVBoxLayout* layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    GlowPanel* inspector = new GlowPanel(backdrop);
    QVBoxLayout* top = new QVBoxLayout(inspector);
    top->setContentsMargins(15, 15, 15, 15);
    top->addWidget(makeLabel("Inspector", "section"));
    inspectorTitle = makeLabel("", "appTitle");
    inspectorBody = makeLabel("", "muted");
    neighbourList = new ModernList(RowStyle::Neighbour);
    neighbourList->setSelectionMode(QAbstractItemView::NoSelection);
    top->addWidget(inspectorTitle);
    top->addWidget(inspectorBody);
    top->addWidget(neighbourList, 1);
    top->addStretch(0);

    GlowPanel* activity = new GlowPanel(backdrop);
    QVBoxLayout* bottom = new QVBoxLayout(activity);
    bottom->setContentsMargins(15, 15, 15, 15);
    bottom->addWidget(makeLabel("Activity log", "section"));
    logList = new ModernList(RowStyle::Log);
    logList->setSelectionMode(QAbstractItemView::NoSelection);
    bottom->addWidget(logList, 1);

    layout->addWidget(inspector, 3);
    layout->addWidget(activity, 2);
    return column;
}

void MainWindow::applyStyle() {
    setStyleSheet(R"(
        QWidget { color: #F4F9FF; font-size: 13px; background: transparent; }
        QMainWindow { background: #0B162B; }
        QDialog, QFileDialog QWidget { background: #13233F; }
        QToolTip { background: #13233F; color: #F4F9FF; border: 1px solid #38D6EE; padding: 5px 8px; }
        QTabWidget::pane { border: none; border-top: 1px solid rgba(56,214,238,60); }
        QTabBar::tab { background: transparent; color: #A0B4CD; padding: 8px 14px;
                       border: none; border-bottom: 2px solid transparent; }
        QTabBar::tab:hover { color: #F4F9FF; }
        QTabBar::tab:selected { color: #38D6EE; border-bottom: 2px solid #38D6EE; font-weight: 600; }
        QLineEdit, QSpinBox, QComboBox {
            background: rgba(5,12,26,150); border: 1px solid rgba(120,170,215,70);
            border-radius: 9px; padding: 5px 10px; min-height: 20px;
            selection-background-color: #1C6F8C; }
        QLineEdit:hover, QSpinBox:hover, QComboBox:hover { border-color: rgba(56,214,238,140); }
        QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border: 1px solid #38D6EE; }
        QSpinBox::up-button, QSpinBox::down-button { width: 0px; border: none; }
        QSpinBox QLineEdit, QSpinBox QLineEdit:hover, QSpinBox QLineEdit:focus {
            background: transparent; border: none; padding: 0px; min-height: 0px; }
        QComboBox QAbstractItemView { background: #13233F; border: 1px solid #38D6EE;
                      padding: 4px; selection-background-color: #1C4A6B; outline: none; }
        QPushButton { background: rgba(207,244,252,24); border: 1px solid rgba(120,170,215,80);
                      border-radius: 9px; padding: 7px 12px; font-weight: 600; }
        QPushButton:hover { background: rgba(56,214,238,55); border-color: #38D6EE; }
        QPushButton:pressed { background: rgba(56,214,238,100); }
        QPushButton[role="primary"] { color: #07131F; border-color: #38D6EE;
            background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #67E8F9, stop:1 #38BDF8); }
        QPushButton[role="primary"]:hover { background: #A5F3FC; }
        QPushButton[role="danger"] { color: #FCA5A5; border-color: rgba(248,113,113,150); background: rgba(248,113,113,22); }
        QPushButton[role="danger"]:hover { background: rgba(248,113,113,120); color: #FFFFFF; }
        QListWidget { background: transparent; border: none; outline: none; }
        QScrollBar:vertical { background: transparent; width: 7px; margin: 2px 0; }
        QScrollBar::handle:vertical { background: rgba(103,232,249,80); border-radius: 3px; min-height: 28px; }
        QScrollBar::handle:vertical:hover { background: rgba(103,232,249,170); }
        QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
        QSlider::groove:horizontal { height: 4px; background: rgba(160,180,205,60); border-radius: 2px; }
        QSlider::sub-page:horizontal { background: #38D6EE; border-radius: 2px; }
        QSlider::handle:horizontal { background: #F4F9FF; border: 2px solid #38D6EE;
                      width: 10px; margin: -6px 0; border-radius: 7px; }
        QCheckBox::indicator { width: 15px; height: 15px; border-radius: 4px;
                      border: 1px solid rgba(120,170,215,130); background: rgba(5,12,26,150); }
        QCheckBox::indicator:checked { background: #38D6EE; border-color: #A5F3FC; }
        QLabel#appTitle { font-size: 19px; font-weight: 700; }
        QLabel#section { color: #38D6EE; font-weight: 700; }
        QLabel#muted { color: #A0B4CD; }
        QLabel#card { background: rgba(56,214,238,22); border: 1px solid rgba(56,214,238,90);
                      border-radius: 10px; padding: 10px; }
    )");
}

// Eight buildings. Nothing leads INTO the Sports Complex, so it demonstrates
// an unreachable destination. Admin Block -> Cafeteria shows that BFS picks
// 2 hops (610 m) even though a 4-hop route is only 480 m.
void MainWindow::seedCampus() {
    graph.addBuilding(1, "Gate A");
    graph.addBuilding(2, "CS & IT Building");
    graph.addBuilding(3, "Central Library");
    graph.addBuilding(4, "Engineering Hall");
    graph.addBuilding(5, "Student Cafeteria");
    graph.addBuilding(6, "Admin Block");
    graph.addBuilding(7, "Science Labs");
    graph.addBuilding(8, "Sports Complex");

    graph.addPath(1, 6, 100, true);
    graph.addPath(1, 3, 200, true);
    graph.addPath(1, 2, 120, true);
    graph.addPath(2, 4, 150, true);
    graph.addPath(3, 4, 90, true);
    graph.addPath(4, 5, 110, true);
    graph.addPath(6, 7, 130, true);
    graph.addPath(7, 5, 480, false);
    graph.addPath(8, 5, 160, false);
    graph.addPath(8, 3, 220, false);

    canvas->syncWithGraph();
    canvas->placeBuilding(1, QPointF(100, 300));
    canvas->placeBuilding(2, QPointF(330, 230));
    canvas->placeBuilding(3, QPointF(310, 440));
    canvas->placeBuilding(4, QPointF(560, 330));
    canvas->placeBuilding(5, QPointF(810, 300));
    canvas->placeBuilding(6, QPointF(230, 90));
    canvas->placeBuilding(7, QPointF(610, 90));
    canvas->placeBuilding(8, QPointF(680, 500));

    refreshAll();
    setComboId(startCombo, 1);
    setComboId(endCombo, 5);
    setComboId(fromCombo, 1);
    setComboId(toCombo, 4);

    addLog("Campus loaded: 8 buildings.", theme::CYAN);
}

// ============================================================ operations

QString MainWindow::nameOf(int id) const {
    const int i = graph.findBuildingIndexById(id);
    return i < 0 ? QString("?") : QString::fromStdString(graph.buildingAt(i).name);
}

void MainWindow::addLog(const QString& message, const QColor& color) {
    // newest first
    logList->addRow(QString(), message, QTime::currentTime().toString("HH:mm:ss"),
                    QString(), color, 0);
    logList->scrollToTop();
    if (logList->count() > 100) delete logList->takeItem(logList->count() - 1);
}

void MainWindow::notify(const QString& message, ToastKind kind) {
    toast->showMessage(message, kind);

    QColor color = theme::CYAN;
    if (kind == ToastKind::Success) color = theme::GREEN;
    if (kind == ToastKind::Warning) color = theme::AMBER;
    if (kind == ToastKind::Error) color = theme::RED;
    addLog(message, color);
}

void MainWindow::addBuilding() {
    const int id = idSpin->value();
    const QString name = nameEdit->text().trimmed();
    const GraphStatus status = graph.addBuilding(id, name.toStdString());
    if (status != GraphStatus::Ok) {
        notify(statusMessage(status), ToastKind::Error);
        return;
    }
    canvas->syncWithGraph();
    refreshAll();
    selectBuilding(id);
    notify("Added building: " + name, ToastKind::Success);
}

void MainWindow::updateBuilding() {
    const int id = idSpin->value();
    const QString name = nameEdit->text().trimmed();
    const GraphStatus status = graph.updateBuilding(id, name.toStdString());
    if (status != GraphStatus::Ok) {
        notify(statusMessage(status), ToastKind::Error);
        return;
    }
    canvas->syncWithGraph();
    refreshAll();
    selectBuilding(id);
    notify(QString("Building %1 renamed to %2").arg(QString::number(id), name),
           ToastKind::Success);
}

void MainWindow::deleteBuilding() {
    const int id = idSpin->value();
    const QString name = nameOf(id);
    const GraphStatus status = graph.deleteBuilding(id);
    if (status != GraphStatus::Ok) {
        notify(statusMessage(status), ToastKind::Error);
        return;
    }
    canvas->syncWithGraph();
    refreshAll();
    selectBuilding(-1);
    notify("Deleted building and its paths: " + name, ToastKind::Success);
}

// A number searches by ID; anything else searches by name.
// Pressing Find again moves to the next name match.
void MainWindow::searchBuilding() {
    const QString text = searchEdit->text().trimmed();
    if (text.isEmpty()) {
        notify("Type an ID or a name to search for", ToastKind::Warning);
        return;
    }
    bool isNumber = false;
    const int id = text.toInt(&isNumber);
    int index = isNumber ? graph.findBuildingIndexById(id) : -1;
    if (index < 0) index = graph.findBuildingIndexByName(text.toStdString(), searchStart);

    if (index < 0) {
        notify("No building matches: " + text, ToastKind::Error);
        return;
    }
    searchStart = index + 1;
    selectBuilding(graph.buildingAt(index).id);
    notify("Found: " + QString::fromStdString(graph.buildingAt(index).name), ToastKind::Info);
}

void MainWindow::addPath() {
    const int from = comboId(fromCombo);
    const int to = comboId(toCombo);
    const GraphStatus status =
        graph.addPath(from, to, distanceSpin->value(), !oneWayCheck->isChecked());
    if (status != GraphStatus::Ok && status != GraphStatus::Updated) {
        notify(statusMessage(status), ToastKind::Error);
        return;
    }
    canvas->syncWithGraph();
    refreshAll();
    const QString route = nameOf(from) + (oneWayCheck->isChecked() ? " -> " : " <-> ") + nameOf(to);
    if (status == GraphStatus::Updated)
        notify("Distance updated: " + route, ToastKind::Info);
    else
        notify("Path saved: " + route, ToastKind::Success);
}

void MainWindow::deletePath() {
    const int from = comboId(fromCombo);
    const int to = comboId(toCombo);
    const bool bothWays = !oneWayCheck->isChecked();
    const GraphStatus status = graph.deletePath(from, to, bothWays);
    if (status != GraphStatus::Ok) {
        notify(statusMessage(status), ToastKind::Error);
        return;
    }
    canvas->syncWithGraph();
    refreshAll();
    notify("Deleted path: " + nameOf(from) + (bothWays ? " <-> " : " -> ") + nameOf(to),
           ToastKind::Success);
}

void MainWindow::runBfs() {
    const int from = comboId(startCombo);
    const int to = comboId(endCombo);

    canvas->clearBfs();
    const GraphStatus status = graph.bfs(from, to, lastResult);
    if (status != GraphStatus::Ok) {
        notify(statusMessage(status), ToastKind::Error);
        return;
    }
    lastStartId = from;
    lastEndId = to;
    canvas->setStepInterval(1200 - speedSlider->value() * 100);
    canvas->startBfs(lastResult, from, to);
    notify("Running BFS: " + nameOf(from) + " -> " + nameOf(to), ToastKind::Info);
}

void MainWindow::showRouteResult(bool found) {
    resultLabel->show();
    if (!found) {
        const QString message = "No route from " + nameOf(lastStartId) + " to " +
                                nameOf(lastEndId) + " (unreachable)";
        resultLabel->setText(message);
        notify(message, ToastKind::Error);
        return;
    }

    QString route;
    for (int i = 0; i < lastResult.pathLength; i++) {
        if (i > 0) route += "\n  -> ";
        route += nameOf(lastResult.path[i]);
    }
    resultLabel->setText(QString("Hops: %1\nTotal distance: %2 m\n\n")
                             .arg(lastResult.hopCount())
                             .arg(lastResult.totalDistance) + route);
    notify(QString("Route found: %1 hop(s), %2 m")
               .arg(lastResult.hopCount())
               .arg(lastResult.totalDistance),
           ToastKind::Success);
}

// ============================================================ refreshing

void MainWindow::selectBuilding(int id) {
    canvas->setSelectedBuilding(id);

    buildingList->clearSelection();
    const int index = graph.findBuildingIndexById(id);
    if (index >= 0) {
        buildingList->setCurrentRow(index);        // list order = array order
        idSpin->setValue(id);
        nameEdit->setText(nameOf(id));
        setComboId(fromCombo, id);
    }
    refreshInspector();
}

void MainWindow::refreshCombo(QComboBox* combo) {
    const int previous = comboId(combo);
    combo->clear();
    for (int i = 0; i < graph.buildingCount(); i++) {
        const Building& b = graph.buildingAt(i);
        combo->addItem(QString("%1 - %2").arg(QString::number(b.id),
                                              QString::fromStdString(b.name)), b.id);
    }
    setComboId(combo, previous);
}

void MainWindow::refreshAll() {
    refreshCombo(fromCombo);
    refreshCombo(toCombo);
    refreshCombo(startCombo);
    refreshCombo(endCombo);

    buildingList->clear();
    pathList->clear();
    for (int i = 0; i < graph.buildingCount(); i++) {
        const Building& b = graph.buildingAt(i);
        int degree = 0;
        for (const EdgeNode* e = b.adjHead; e != nullptr; e = e->next) degree++;

        QListWidgetItem* item = buildingList->addRow(
            theme::shortName(graph, i), QString::fromStdString(b.name),
            QString("ID %1").arg(b.id), QString("%1 out").arg(degree), theme::CYAN);
        item->setData(Qt::UserRole, b.id);

        for (const EdgeNode* e = b.adjHead; e != nullptr; e = e->next) {
            const Building& d = graph.buildingAt(e->destIndex);
            QListWidgetItem* edge = pathList->addRow(
                theme::shortName(graph, i), "to " + QString::fromStdString(d.name),
                "from " + QString::fromStdString(b.name),
                QString("%1 m").arg(e->distance), theme::CYAN);
            edge->setData(Qt::UserRole, b.id);
            edge->setData(Qt::UserRole + 1, d.id);
            edge->setToolTip(nameOf(b.id) + " -> " + nameOf(d.id));
        }
    }

    statsLabel->setText(QString("%1 / %2 buildings, %3 directed edges")
                            .arg(graph.buildingCount())
                            .arg(MAX_BUILDINGS)
                            .arg(graph.edgeCount()));

    int freeId = 1;
    while (graph.findBuildingIndexById(freeId) >= 0) freeId++;
    idSpin->setValue(freeId);
    nameEdit->clear();
    refreshInspector();
}

// Shows the selected building's linked list exactly as stored in memory.
void MainWindow::refreshInspector() {
    const int id = canvas->selectedBuilding();
    const int index = graph.findBuildingIndexById(id);
    neighbourList->clear();
    if (index < 0) {
        inspectorTitle->setText("No selection");
        inspectorBody->setText("Click a building on the map to see its neighbours.");
        neighbourList->hide();
        return;
    }

    inspectorTitle->setText(nameOf(id));
    int outgoing = 0;
    for (const EdgeNode* e = graph.buildingAt(index).adjHead; e != nullptr; e = e->next) {
        const Building& d = graph.buildingAt(e->destIndex);
        neighbourList->addRow(theme::shortName(graph, e->destIndex),
                              QString::fromStdString(d.name),
                              QString("node %1  |  ID %2").arg(++outgoing).arg(d.id),
                              QString("%1 m").arg(e->distance), theme::GREEN);
    }
    neighbourList->setVisible(outgoing > 0);

    int incoming = 0;
    for (int i = 0; i < graph.buildingCount(); i++) {
        if (graph.findEdge(i, index) != nullptr) incoming++;
    }
    inspectorBody->setText(QString("ID %1  |  array index %2\nOutgoing %3  |  Incoming %4\n"
                                   "adjHead list, in memory order%5")
                               .arg(id).arg(index).arg(outgoing).arg(incoming)
                               .arg(outgoing > 0 ? "" : ": nullptr"));
}
