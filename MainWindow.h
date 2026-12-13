// MainWindow.h - control sidebar, inspector, activity log and toast banner.
#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QCheckBox>
#include <QComboBox>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QPropertyAnimation>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>

#include "CampusCanvas.h"
#include "CampusGraph.h"
#include "Widgets.h"

enum class ToastKind { Success, Info, Warning, Error };

// Non-blocking status banner that slides and fades in over the map.
class Toast : public QLabel {
    Q_OBJECT
public:
    explicit Toast(QWidget* parent);
    void showMessage(const QString& message, ToastKind kind);

private:
    QGraphicsOpacityEffect* effect;
    QPropertyAnimation* fade;
    QPropertyAnimation* slide;
    QTimer hideTimer;
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    CampusGraph graph;                  // declared first: the canvas reads it
    CampusCanvas* canvas = nullptr;
    Backdrop* backdrop = nullptr;
    Toast* toast = nullptr;

    // Buildings tab
    QSpinBox* idSpin = nullptr;
    QLineEdit* nameEdit = nullptr;
    QLineEdit* searchEdit = nullptr;
    ModernList* buildingList = nullptr;
    // Paths tab
    QComboBox* fromCombo = nullptr;
    QComboBox* toCombo = nullptr;
    QSpinBox* distanceSpin = nullptr;
    QCheckBox* oneWayCheck = nullptr;
    ModernList* pathList = nullptr;
    // Route tab
    QComboBox* startCombo = nullptr;
    QComboBox* endCombo = nullptr;
    QSlider* speedSlider = nullptr;
    QLabel* stepLabel = nullptr;
    QLabel* queueLabel = nullptr;
    QLabel* resultLabel = nullptr;
    // Right column
    QLabel* statsLabel = nullptr;
    QLabel* inspectorTitle = nullptr;
    QLabel* inspectorBody = nullptr;
    ModernList* neighbourList = nullptr;
    ModernList* logList = nullptr;

    BfsResult lastResult;
    int lastStartId = -1;
    int lastEndId = -1;
    int searchStart = 0;

    QWidget* buildBuildingsTab();
    QWidget* buildPathsTab();
    QWidget* buildRouteTab();
    QWidget* buildRightColumn();
    void addLog(const QString& message, const QColor& color);
    void applyStyle();
    void seedCampus();

    void addBuilding();
    void updateBuilding();
    void deleteBuilding();
    void searchBuilding();
    void addPath();
    void deletePath();
    void runBfs();
    void showRouteResult(bool found);

    void selectBuilding(int id);
    void refreshAll();
    void refreshCombo(QComboBox* combo);
    void refreshInspector();
    void notify(const QString& message, ToastKind kind);
    QString nameOf(int id) const;
};

#endif
