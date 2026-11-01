#include "graphingwindow.h"
#include "ui_graphingwindow.h"
#include "newgraphdialog.h"
#include "mainwindow.h"
#include "helpwindow.h"
#include "utility.h"
#include "theme.h"
#include <QDebug>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

GraphingWindow::GraphingWindow(const FrameListView *frames, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::GraphingWindow)
{
    ui->setupUi(this);
#ifdef Q_OS_WASM
    // web-savvycan: as the connection window: a Qt::Window is frameless and covers the main window's menus in the
    // browser; as a dialog it has Qt's title bar and close button and can be moved aside.
    setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint | Qt::WindowMaximizeButtonHint);
#else
    setWindowFlags(Qt::Window);
#endif

    readSettings();

    modelFrames = frames;
    dbcHandler = DBCHandler::getReference();
    // web-savvycan: a DBC signal removed (or its message or file) leaves its graph decoding the same bits with the
    // same scale and offset, without the DBC signal (its pointer would point at freed memory)
    connect(dbcHandler, &DBCHandler::signalsRemoved, this, [this]() {
        for (GraphParams &g : graphParams)
            if (g.associatedSignal && !dbcHandler->isLiveSignal(g.associatedSignal)) g.associatedSignal = nullptr;
    });

    ui->graphingView->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectAxes |
                                    QCP::iSelectLegend | QCP::iSelectPlottables);

    ui->graphingView->xAxis->setRange(0, 8);
    ui->graphingView->yAxis->setRange(0, 255);
    ui->graphingView->axisRect()->setupFullAxesBox();

    //ui->graphingView->plotLayout()->insertRow(0);
    //ui->graphingView->plotLayout()->addElement(0, 0, new QCPPlotTitle(ui->graphingView, "Data Graphing"));

    ui->graphingView->xAxis->setLabel("Time Axis");
    ui->graphingView->yAxis->setLabel("Value Axis");
    ui->graphingView->xAxis->setNumberFormat("f");
    if (Utility::timeStyle == TS_SECONDS) ui->graphingView->xAxis->setNumberPrecision(6);
        else ui->graphingView->xAxis->setNumberPrecision(0);

    if (Utility::timeStyle == TS_CLOCK)
    {
        QSharedPointer timeTicker = QSharedPointer<QCPAxisTickerTime>::create();
        timeTicker->setTimeFormat("%h:%m:%s.%z");
        ui->graphingView->xAxis->setTicker(timeTicker);
    }

    ui->graphingView->legend->setVisible(true);
    QFont legendFont = font();
    legendFont.setPointSize(10);
    QFont legendSelectedFont = font();
    legendSelectedFont.setPointSize(12);
    legendSelectedFont.setBold(true);
    ui->graphingView->legend->setFont(legendFont);
    ui->graphingView->legend->setSelectedFont(legendSelectedFont);
    ui->graphingView->legend->setSelectableParts(QCPLegend::spItems); // legend box shall not be selectable, only legend items

    locationText = new QCPItemText(ui->graphingView);
    locationText->position->setType(QCPItemPosition::ptAxisRectRatio);
    locationText->position->setCoords(QPointF(0.16, 0.03));
    locationText->setText("X: 0  Y: 0");
    locationText->setFont(legendSelectedFont);

    itemTracer = new QCPItemTracer(ui->graphingView);
    itemTracer->setInterpolating(true);
    itemTracer->setVisible(false); //no graph selected yet
    itemTracer->setStyle(QCPItemTracer::tsCircle);
    itemTracer->setSize(20);

    // connect slot that ties some axis selections together (especially opposite axes):
    connect(ui->graphingView, SIGNAL(selectionChangedByUser()), this, SLOT(selectionChanged()));
    //connect up the mouse controls
    connect(ui->graphingView, SIGNAL(plottableDoubleClick(QCPAbstractPlottable*,int,QMouseEvent*)), this, SLOT(plottableDoubleClick(QCPAbstractPlottable*,int,QMouseEvent*)));
    connect(ui->graphingView, SIGNAL(plottableClick(QCPAbstractPlottable*,int,QMouseEvent*)), this, SLOT(plottableClick(QCPAbstractPlottable*,int,QMouseEvent*)));
    connect(ui->graphingView, SIGNAL(mousePress(QMouseEvent*)), this, SLOT(mousePress()));
    connect(ui->graphingView, SIGNAL(mouseWheel(QWheelEvent*)), this, SLOT(mouseWheel()));

    // make bottom and left axes transfer their ranges to top and right axes:
    connect(ui->graphingView->xAxis, SIGNAL(rangeChanged(QCPRange)), ui->graphingView->xAxis2, SLOT(setRange(QCPRange)));
    connect(ui->graphingView->yAxis, SIGNAL(rangeChanged(QCPRange)), ui->graphingView->yAxis2, SLOT(setRange(QCPRange)));

    //connect(ui->graphingView, SIGNAL(titleDoubleClick(QMouseEvent*,QCPTextElement*)), this, SLOT(titleDoubleClick(QMouseEvent*,QCPTextElement*)));
    connect(ui->graphingView, SIGNAL(axisDoubleClick(QCPAxis*,QCPAxis::SelectablePart,QMouseEvent*)), this, SLOT(axisDoubleClick(QCPAxis*,QCPAxis::SelectablePart)));
    connect(ui->graphingView, SIGNAL(legendDoubleClick(QCPLegend*,QCPAbstractLegendItem*,QMouseEvent*)), this, SLOT(legendDoubleClick(QCPLegend*,QCPAbstractLegendItem*)));
    connect(ui->graphingView, SIGNAL(legendClick(QCPLegend*,QCPAbstractLegendItem*,QMouseEvent*)), this, SLOT(legendSingleClick(QCPLegend*,QCPAbstractLegendItem*)));

    connect(MainWindow::getReference(), SIGNAL(framesUpdated(int)), this, SLOT(updatedFrames(int)));

    // setup policy and connect slot for context menu popup:
    ui->graphingView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->graphingView, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(contextMenuRequest(QPoint)));

    selectedPen.setWidth(3);
    selectedPen.setStyle(Qt::DashLine);
    selectedPen.setColor(Theme::isDark() ? QColor(0x50, 0x90, 0xff) : QColor(Qt::blue)); // web-savvycan: shows on dark

    //ui->graphingView->setAttribute(Qt::WA_AcceptTouchEvents);

    if (useOpenGL)
    {
        //Fix the device pixel ratio for openGL so the graph doesn't render double sized
        ui->graphingView->setBufferDevicePixelRatio(1);
        
        ui->graphingView->setAntialiasedElements(QCP::aeAll);
        //ui->graphingView->setNoAntialiasingOnDrag(true);
        ui->graphingView->setOpenGl(true);
    }
    else
    {
        ui->graphingView->setOpenGl(false);
        ui->graphingView->setAntialiasedElements(QCP::aeNone);
    }

    needScaleSetup = true;
    followGraphEnd = true; // web-savvycan: live graphs follow the newest data (owner 2026-10-29); View > Follow End of Graph

    setupMenuBar();
}

GraphingWindow::~GraphingWindow()
{
    delete ui;
}

void GraphingWindow::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    installEventFilter(this);
    readSettings();
    ui->graphingView->replot();
}

void GraphingWindow::closeEvent(QCloseEvent *event)
{
    Q_UNUSED(event);
    removeEventFilter(this);
    writeSettings();
}

void GraphingWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange)
    {
        if(this->isActiveWindow())
        {
            setWindowOpacity(1);
            ui->graphingView->repaint();
            qDebug() << "Show";
        }
        else
        {
            //setWindowOpacity(0.25);
            // widget is now inactive
            qDebug() << "Hide";
        }
    }
}

void GraphingWindow::readSettings()
{
    QSettings settings;
    if (settings.value("Main/SaveRestorePositions", false).toBool())
    {
        resize(settings.value("Graphing/WindowSize", QSize(800, 600)).toSize());
        move(Utility::constrainedWindowPos(settings.value("Graphing/WindowPos", QPoint(50, 50)).toPoint()));
    }

    useOpenGL = settings.value("Main/UseOpenGL", false).toBool();
}

void GraphingWindow::writeSettings()
{
    QSettings settings;

    if (settings.value("Main/SaveRestorePositions", false).toBool())
    {
        settings.setValue("Graphing/WindowSize", size());
        settings.setValue("Graphing/WindowPos", pos());
    }
}

void GraphingWindow::updatedFrames(int numFrames)
{
    CommFrame thisFrame;
    QVector<double> x, y;
    bool appendedToGraph = false;
    bool needReplot = false;
    double newMin = std::numeric_limits<double>::infinity(), newMax = -newMin; // the new points' values

    if (numFrames == -1) //all frames deleted. Kill the display
    {
        //removeAllGraphs();
        //now instead of removing the graphs regenerate them which will blank them out but leave them there in case
        //more traffic that matches comes in or someone otherwise loads more data
        ui->graphingView->clearGraphs(); //temporarily remove the graphs from the graph view
        for (int i = 0; i < graphParams.count(); i++)
        {
            createGraph(graphParams[i], false); //regenerate each one
        }
        ui->graphingView->replot(); //now, redisplay them all

    }
    else if (numFrames == -2) //all new set of frames. Reset
    {
        //there shouldn't be any need to actually remove the graphs.
        //regenerate them instead
        ui->graphingView->clearGraphs(); //temporarily remove the graphs from the graph view
        //needScaleSetup = true;
        for (int i = 0; i < graphParams.count(); i++)
        {
            createGraph(graphParams[i], false); //regenerate each one
        }
        ui->graphingView->replot(); //now, redisplay them all
    }
    else //just got some new frames. See if they are relevant.
    {  
        if (numFrames > modelFrames->count()) return;

        for (int j = 0; j < graphParams.count(); j++)
        {
            appendedToGraph = false;
            x.clear();
            y.clear();
            for (int i = modelFrames->count() - numFrames; i < modelFrames->count(); i++)
            {
                thisFrame = modelFrames->at(i);
                if ( graphParams[j].ID == thisFrame.frameId() && thisFrame.isDataFrame() // web-savvycan: as createGraph
                     && ( (graphParams[j].bus == -1) || (graphParams[j].bus == thisFrame.getBus()) ) && ( (graphParams[j].frameLen == -1) || (graphParams[j].frameLen == thisFrame.payload().length()) ) )
                {
                    appendToGraph(graphParams[j], thisFrame, x, y);
                    appendedToGraph = true;
                }
            }
            if (appendedToGraph)
            {
                // web-savvycan (usability study M4): the dummy point at time 0 goes when the real frames come (Reset
                // View then started at 0, a long empty stretch before the data)
                if (graphParams[j].placeholder)
                {
                    graphParams[j].placeholder = false;
                    graphParams[j].ref->data()->clear();
                    graphParams[j].samples = 0;
                    needScaleSetup = true;
                }
                graphParams[j].ref->addData(x, y);
                boundGraph(graphParams[j]); // web-savvycan: amortised O(new points); see boundGraph()
                needReplot = true;
                for (double v : y) { newMin = qMin(newMin, v); newMax = qMax(newMax, v); }
            }
        }

        if (needReplot)
        {
            if (needScaleSetup) // web-savvycan: the first points of a window whose graphs were made before their frames came
            {
                needScaleSetup = false;
                ui->graphingView->rescaleAxes();
                ui->graphingView->axisRect()->setupFullAxesBox();
            }
            else if (followGraphEnd)
            {
                //find the current X span and maintain that span but move the end of it over to match the new end
                //of the actual graph. This causes the view to move with the data to always show the end
                QCPRange range = ui->graphingView->xAxis->range();
                double size = range.size();
                // web-savvycan: the newest point of any graph, not only of the last one (G9); the data is sorted
                double end = -std::numeric_limits<double>::infinity();
                double start = std::numeric_limits<double>::infinity();
                for (int g = 0; g < ui->graphingView->graphCount(); g++)
                {
                    const QSharedPointer<QCPGraphDataContainer> data = ui->graphingView->graph(g)->data();
                    if (!data->isEmpty())
                    {
                        end = qMax(end, (data->constEnd() - 1)->key);
                        start = qMin(start, data->constBegin()->key);
                    }
                }
                if (std::isfinite(end))
                {
                    // web-savvycan (usability study M4): never narrower than the data, up to a second of it (a graph
                    // made before its ID was on the bus took the first frame's few µs as its span, forever: a flat line)
                    const double second = Utility::timeStyle == TS_MICROS ? 1000000.0 : 1.0;
                    size = qMax(size, qMin(end - start, second));
                    ui->graphingView->xAxis->setRange(end - size, end);
                }
                // web-savvycan: the value axis grows to take in new values (never shrinks, so it doesn't jump);
                // without this a live signal runs off the range it had when the graph was made.
                QCPRange yRange = ui->graphingView->yAxis->range();
                if (newMin < yRange.lower || newMax > yRange.upper)
                {
                    const double lower = qMin(yRange.lower, newMin), upper = qMax(yRange.upper, newMax);
                    const double margin = qMax((upper - lower) * 0.05, 1e-9);
                    ui->graphingView->yAxis->setRange(newMin < yRange.lower ? lower - margin : yRange.lower,
                                                      newMax > yRange.upper ? upper + margin : yRange.upper);
                }
            }
            ui->graphingView->replot();
        }
    }
}

void GraphingWindow::plottableClick(QCPAbstractPlottable* plottable, int dataIdx, QMouseEvent* event)
{
    Q_UNUSED(dataIdx);
    qDebug() << "plottableClick";
    double x, y;
    QCPGraph *graph = reinterpret_cast<QCPGraph *>(plottable);
    graph->pixelsToCoords(event->position(), x, y);
    locationText->setText("X: " + QString::number(x, 'f', 3) + " Y: " + QString::number(y, 'f', 3));
}

void GraphingWindow::plottableDoubleClick(QCPAbstractPlottable* plottable, int dataIdx, QMouseEvent* event)
{
    Q_UNUSED(dataIdx);
    qDebug() << "plottableDoubleClick";
    int id = 0;
    //apply transforms to get the X axis value where we double clicked
    double coord = plottable->keyAxis()->pixelToCoord(event->position().x());
    id = plottable->property("id").toInt();
    if (Utility::timeStyle == TS_SECONDS) emit sendCenterTimeID(id, coord);
    else emit sendCenterTimeID(id, coord / 1000000.0);

    double x, y;
    QCPGraph *graph = reinterpret_cast<QCPGraph *>(plottable);
    graph->pixelsToCoords(event->position(), x, y);
    x = ui->graphingView->xAxis->pixelToCoord(event->position().x());

    itemTracer->setGraph(graph);
    itemTracer->setVisible(true);
    itemTracer->setInterpolating(true);
    itemTracer->setGraphKey(x);
    itemTracer->updatePosition();
    qDebug() << "val " << itemTracer->position->value();
    locationText->setText("X: " + QString::number(x) + " Y: " + QString::number(itemTracer->position->value()));
}

void GraphingWindow::gotCenterTimeID(uint32_t ID, double timestamp)
{
    Q_UNUSED(ID)
    //its problematic to try to highlight a graph since we get the ID
    //and timestamp not the signal in question so there is no real way
    //to know which graph. But, if that changes here is a stub
    //for (int i = 0; i < graphParams.count(); i++)
    //{
    //}

    qDebug() << "Trying to center graph on timestamp: " << timestamp;

    QCPRange range = ui->graphingView->xAxis->range();
    double offset = range.size() / 2.0;
    if (Utility::timeStyle != TS_SECONDS) timestamp *= 1000000.0; //timestamp is always in seconds when being passed so convert if necessary
    ui->graphingView->xAxis->setRange(timestamp - offset, timestamp + offset);
    ui->graphingView->replot();
}

void GraphingWindow::titleDoubleClick(QMouseEvent* event, QCPTextElement* title)
{
  Q_UNUSED(event)
  Q_UNUSED(title)
    qDebug() << "title Double Click";
  // Set the plot title by double clicking on it

    /*
  bool ok;
  QString newTitle = QInputDialog::getText(this, "SavvyCAN Graphing", "New plot title:", QLineEdit::Normal, title->text(), &ok);
  if (ok)
  {
    title->setText(newTitle);
    ui->graphingView->replot();
  } */

  editSelectedGraph();
}

void GraphingWindow::axisDoubleClick(QCPAxis *axis, QCPAxis::SelectablePart part)
{
  qDebug() << "axisDoubleClick";
  if (part == QCPAxis::spAxisLabel) // Set an axis label by double clicking on it
  {
    bool ok;
    QString newLabel = QInputDialog::getText(this, "SavvyCAN Graphing", "New axis label:", QLineEdit::Normal, axis->label(), &ok);
    if (ok)
    {
      axis->setLabel(newLabel);
      ui->graphingView->replot();
    }
  } else if (part == QCPAxis::spAxis) // Resize an axis to fit by double clicking it
  {
    this->rescaleAxis(axis);
    ui->graphingView->replot();
  }
}

void GraphingWindow::legendSingleClick(QCPLegend *legend, QCPAbstractLegendItem *item)
{
   // select a graph by clicking on the legend
   qDebug() << "Legend Single Click " << item;
   Q_UNUSED(legend)
   if (item) // only react if item was clicked (user could have clicked on border padding of legend where there is no item, then item is 0)
   {
      QCPPlottableLegendItem *plItem = qobject_cast<QCPPlottableLegendItem*>(item);
      if (!plItem) return;
      QCPGraph *pGraph = qobject_cast<QCPGraph *>(plItem->plottable());
      if (!pGraph) return;
      QCPDataSelection sel;
      QCPDataRange rang;
      rang.setBegin(0);
      rang.setEnd(pGraph->dataCount());
      sel.addDataRange(rang);
      pGraph->setSelection(sel);
   }
}

void GraphingWindow::legendDoubleClick(QCPLegend *legend, QCPAbstractLegendItem *item)
{
   // edit a graph by double clicking on its legend item
   qDebug() << "Legend Double Click " << item;
   Q_UNUSED(legend)
   if (item) // only react if item was clicked (user could have clicked on border padding of legend where there is no item, then item is 0)
   {
      QCPPlottableLegendItem *plItem = qobject_cast<QCPPlottableLegendItem*>(item);
      if (!plItem) return;
      QCPGraph *pGraph = qobject_cast<QCPGraph *>(plItem->plottable());
      if (!pGraph) return;
      QCPDataSelection sel;
      QCPDataRange rang;
      rang.setBegin(0);
      rang.setEnd(pGraph->dataCount());
      sel.addDataRange(rang);
      pGraph->setSelection(sel);
      editSelectedGraph();
   }
}

void GraphingWindow::selectionChanged()
{
  /*
   normally, axis base line, axis tick labels and axis labels are selectable separately, but we want
   the user only to be able to select the axis as a whole, so we tie the selected states of the tick labels
   and the axis base line together. However, the axis label shall be selectable individually.

   The selection state of the left and right axes shall be synchronized as well as the state of the
   bottom and top axes.

   Further, we want to synchronize the selection of the graphs with the selection state of the respective
   legend item belonging to that graph. So the user can select a graph by either clicking on the graph itself
   or on its legend item.
  */

    qDebug() << "SelectionChanged";

  // make top and bottom axes be selected synchronously, and handle axis and tick labels as one selectable object:
  if (ui->graphingView->xAxis->selectedParts().testFlag(QCPAxis::spAxis) || ui->graphingView->xAxis->selectedParts().testFlag(QCPAxis::spTickLabels) ||
      ui->graphingView->xAxis2->selectedParts().testFlag(QCPAxis::spAxis) || ui->graphingView->xAxis2->selectedParts().testFlag(QCPAxis::spTickLabels))
  {
    ui->graphingView->xAxis2->setSelectedParts(QCPAxis::spAxis|QCPAxis::spTickLabels);
    ui->graphingView->xAxis->setSelectedParts(QCPAxis::spAxis|QCPAxis::spTickLabels);
  }
  // make left and right axes be selected synchronously, and handle axis and tick labels as one selectable object:
  if (ui->graphingView->yAxis->selectedParts().testFlag(QCPAxis::spAxis) || ui->graphingView->yAxis->selectedParts().testFlag(QCPAxis::spTickLabels) ||
      ui->graphingView->yAxis2->selectedParts().testFlag(QCPAxis::spAxis) || ui->graphingView->yAxis2->selectedParts().testFlag(QCPAxis::spTickLabels))
  {
    ui->graphingView->yAxis2->setSelectedParts(QCPAxis::spAxis|QCPAxis::spTickLabels);
    ui->graphingView->yAxis->setSelectedParts(QCPAxis::spAxis|QCPAxis::spTickLabels);
  }

  // synchronize selection of graphs with selection of corresponding legend items:
  for (int i=0; i<ui->graphingView->graphCount(); ++i)
  {
    QCPGraph *graph = ui->graphingView->graph(i);
    QCPPlottableLegendItem *item = ui->graphingView->legend->itemWithPlottable(graph);
    if (item && (item->selected() || graph->selected()))
    {
      item->setSelected(true);
      //select graph too.
      QCPDataSelection sel;
      QCPDataRange rang;
      rang.setBegin(0);
      rang.setEnd(graph->dataCount());
      sel.addDataRange(rang);
      graph->setSelection(sel);
    }
  }

  bool hasSelection = ui->graphingView->selectedGraphs().size() > 0;
  actEditSelected->setEnabled(hasSelection);
  actRemoveSelected->setEnabled(hasSelection);
}

void GraphingWindow::mousePress()
{
  // if an axis is selected, only allow the direction of that axis to be dragged
  // if no axis is selected, both directions may be dragged

  if (ui->graphingView->xAxis->selectedParts().testFlag(QCPAxis::spAxis))
    ui->graphingView->axisRect()->setRangeDrag(ui->graphingView->xAxis->orientation());
  else if (ui->graphingView->yAxis->selectedParts().testFlag(QCPAxis::spAxis))
    ui->graphingView->axisRect()->setRangeDrag(ui->graphingView->yAxis->orientation());
  else
    ui->graphingView->axisRect()->setRangeDrag(Qt::Horizontal|Qt::Vertical);
}

void GraphingWindow::mouseWheel()
{
  // if an axis is selected, only allow the direction of that axis to be zoomed
  // if no axis is selected, both directions may be zoomed

  if (ui->graphingView->xAxis->selectedParts().testFlag(QCPAxis::spAxis))
    ui->graphingView->axisRect()->setRangeZoom(ui->graphingView->xAxis->orientation());
  else if (ui->graphingView->yAxis->selectedParts().testFlag(QCPAxis::spAxis))
    ui->graphingView->axisRect()->setRangeZoom(ui->graphingView->yAxis->orientation());
  else
    ui->graphingView->axisRect()->setRangeZoom(Qt::Horizontal|Qt::Vertical);
}

bool GraphingWindow::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::KeyRelease) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        switch (keyEvent->key())
        {
        case Qt::Key_Plus:
            zoomIn();
            break;
        case Qt::Key_Minus:
            zoomOut();
            break;
        case Qt::Key_R: // web-savvycan: Reset View (as Temporal Graph's R)
            resetView();
            break;
        case Qt::Key_F1:
            HelpWindow::getRef()->showHelp("graphwindow.md");
            break;
        }
        return true;
    } else if (event->type() == QEvent::TouchBegin)
    {
        qDebug() << "Touch begin";
    } else if (event->type() == QEvent::TouchCancel)
    {
        qDebug() << "Touch cancel";
    } else if (event->type() == QEvent::TouchEnd)
    {
        qDebug() << "Touch End";
    } else if (event->type() == QEvent::TouchUpdate)
    {
        qDebug() << "Touch Update";
    } else {
        // standard event processing
        return QObject::eventFilter(obj, event);
    }

    return false;
}

void GraphingWindow::resetView()
{
    // web-savvycan: from the plot's own data (the envelope keeps every extreme, so the ranges are the session's)
    QCPRange keys, values;
    bool any = false;
    for (int i = 0; i < ui->graphingView->graphCount(); i++)
    {
        bool foundKeys = false, foundValues = false;
        const QCPRange k = ui->graphingView->graph(i)->getKeyRange(foundKeys);
        const QCPRange v = ui->graphingView->graph(i)->getValueRange(foundValues);
        if (!foundKeys || !foundValues) continue;
        if (any) { keys.expand(k); values.expand(v); }
        else { keys = k; values = v; any = true; }
    }

    if (any)
    {
        ui->graphingView->xAxis->setRange(keys);
        ui->graphingView->yAxis->setRange(values);
    }
    ui->graphingView->axisRect()->setupFullAxesBox();

    ui->graphingView->replot();
}

void GraphingWindow::zoomIn()
{
    QCPRange xrange = ui->graphingView->xAxis->range();
    QCPRange yrange = ui->graphingView->yAxis->range();
    if (ui->graphingView->xAxis->selectedParts().testFlag(QCPAxis::spAxis))
    {
        ui->graphingView->xAxis->scaleRange(0.666, xrange.center());
    }

    else if (ui->graphingView->yAxis->selectedParts().testFlag(QCPAxis::spAxis))
    {
        ui->graphingView->yAxis->scaleRange(0.666, yrange.center());
    }
    else
    {
        ui->graphingView->xAxis->scaleRange(0.666, xrange.center());
        ui->graphingView->yAxis->scaleRange(0.666, yrange.center());
    }
    ui->graphingView->replot();
}

void GraphingWindow::zoomOut()
{
    QCPRange xrange = ui->graphingView->xAxis->range();
    QCPRange yrange = ui->graphingView->yAxis->range();
    if (ui->graphingView->xAxis->selectedParts().testFlag(QCPAxis::spAxis))
    {
        ui->graphingView->xAxis->scaleRange(1.5, xrange.center());
    }

    else if (ui->graphingView->yAxis->selectedParts().testFlag(QCPAxis::spAxis))
    {
        ui->graphingView->yAxis->scaleRange(1.5, yrange.center());
    }
    else
    {
        ui->graphingView->xAxis->scaleRange(1.5, xrange.center());
        ui->graphingView->yAxis->scaleRange(1.5, yrange.center());
    }
    ui->graphingView->replot();
}

void GraphingWindow::removeSelectedGraph()
{
    if (ui->graphingView->selectedGraphs().size() > 0)
    {
        int idx = -1;
        for (int i = 0; i < graphParams.count(); i++)
        {
            if (graphParams[i].ref == ui->graphingView->selectedGraphs().constFirst())
            {
                idx = i;
                break;
            }
        }

        foreach (QCPItemBracket* brk, graphParams[idx].brackets)
        {
            ui->graphingView->removeItem(brk);
        }

        foreach (QCPItemText* txt, graphParams[idx].bracketTexts)
        {
            ui->graphingView->removeItem(txt);
        }

        graphParams.removeAt(idx);

        ui->graphingView->removeGraph(ui->graphingView->selectedGraphs().constFirst());

        if (graphParams.count() == 0) needScaleSetup = true;

        ui->graphingView->replot();

        bool hasGraphs = ui->graphingView->graphCount() > 0;
        actRemoveAll->setEnabled(hasGraphs);
        actRescale->setEnabled(hasGraphs);
        actEditSelected->setEnabled(false);
        actRemoveSelected->setEnabled(false);
    }
}

void GraphingWindow::editSelectedGraph()
{
    if (ui->graphingView->selectedGraphs().size() > 0)
    {
        int idx = -1;
        for (int i = 0; i < graphParams.count(); i++)
        {
            if (graphParams[i].ref == ui->graphingView->selectedGraphs().constFirst())
            {
                idx = i;
                break;
            }
        }

        qDebug() << "Selected index for editing: " << idx;

        showParamsDialog(idx);

        //ui->graphingView->replot();
    }
}

void GraphingWindow::removeAllGraphs()
{
    QMessageBox::StandardButton confirmDialog;
    confirmDialog = QMessageBox::question(this, "Really?", "Remove all graphs?",
                                  QMessageBox::Yes|QMessageBox::No);
    if (confirmDialog == QMessageBox::Yes)
    {
        ui->graphingView->clearGraphs();
        ui->graphingView->clearItems();
        graphParams.clear();
        needScaleSetup = true;
        ui->graphingView->replot();
        actRemoveAll->setEnabled(false);
        actRescale->setEnabled(false);
        actEditSelected->setEnabled(false);
        actRemoveSelected->setEnabled(false);
    }
}

void GraphingWindow::rescaleAxis(QCPAxis *axis)
{
    axis->rescale(true);
}

void GraphingWindow::rescaleToData()
{
    this->rescaleAxis(ui->graphingView->xAxis);
    this->rescaleAxis(ui->graphingView->yAxis);
    ui->graphingView->replot();
}

void GraphingWindow::toggleFollowMode()
{
    followGraphEnd = !followGraphEnd;
    actFollowEnd->setChecked(followGraphEnd);
}

void GraphingWindow::setupMenuBar()
{
    QMenuBar *menuBar = new QMenuBar(this);
    menuBar->setNativeMenuBar(false);
    menuBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
#ifndef Q_OS_WASM
    menuBar->setMaximumHeight(20);
#endif // web-savvycan: in the browser 20 px is less than the menu bar's font needs: every menu went into its "»"

    // Graph menu
    QMenu *graphMenu = menuBar->addMenu(tr("Graph"));
    graphMenu->addAction(tr("Add New Graph"), this, SLOT(addNewGraph()));
    actEditSelected = graphMenu->addAction(tr("Edit Selected Graph"), this, SLOT(editSelectedGraph()));
    actEditSelected->setEnabled(false);
    actRemoveSelected = graphMenu->addAction(tr("Remove Selected Graph"), this, SLOT(removeSelectedGraph()));
    actRemoveSelected->setEnabled(false);
    actRemoveAll = graphMenu->addAction(tr("Remove All Graphs"), this, SLOT(removeAllGraphs()));
    actRemoveAll->setEnabled(false);
    graphMenu->addSeparator();
    graphMenu->addAction(tr("Save Graph Image"), this, SLOT(saveGraphs()));
    graphMenu->addAction(tr("Save Graph Definitions"), this, SLOT(saveDefinitions()));
    graphMenu->addAction(tr("Load Graph Definitions"), this, SLOT(loadDefinitions()));
    graphMenu->addAction(tr("Save Spreadsheet"), this, SLOT(saveSpreadsheet()));

    // View menu
    QMenu *viewMenu = menuBar->addMenu(tr("View"));
    actFollowEnd = viewMenu->addAction(tr("Follow End of Graph"), this, SLOT(toggleFollowMode()));
    actFollowEnd->setCheckable(true);
    actFollowEnd->setChecked(followGraphEnd);
    viewMenu->addSeparator();
    viewMenu->addAction(tr("Reset View"), this, SLOT(resetView()));
    actRescale = viewMenu->addAction(tr("Rescale to Data"), this, SLOT(rescaleToData()));
    actRescale->setEnabled(false);
    viewMenu->addAction(tr("Zoom In"), this, SLOT(zoomIn()));
    viewMenu->addAction(tr("Zoom Out"), this, SLOT(zoomOut()));

    // Legend menu
    QMenu *legendMenu = menuBar->addMenu(tr("Legend"));
    legendMenu->addAction(tr("Move to Top Left"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignLeft));
    legendMenu->addAction(tr("Move to Top Center"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignHCenter));
    legendMenu->addAction(tr("Move to Top Right"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignRight));
    legendMenu->addAction(tr("Move to Bottom Right"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignBottom|Qt::AlignRight));
    legendMenu->addAction(tr("Move to Bottom Left"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignBottom|Qt::AlignLeft));

#ifdef Q_OS_WASM
    // web-savvycan (owner 2026-11-01): no menu bar in the browser, the graph gets its height: the plot's right-click
    // menu has every entry of Graph, View and Legend (contextMenuRequest). The bar stays (hidden) for the entries'
    // enabled/checked state, which the right-click menu copies.
    menuBar->hide();
#else
    ui->verticalLayout->insertWidget(0, menuBar, 0);
#endif
    ui->verticalLayout->setStretchFactor(ui->graphingView, 1);
}

void GraphingWindow::contextMenuRequest(QPoint pos)
{
  QMenu *menu = new QMenu(this);
  menu->setAttribute(Qt::WA_DeleteOnClose);

#ifdef Q_OS_WASM
  // web-savvycan: the menu bar's three menus, grouped as they were (the browser has no menu bar in this window)
  {
    const bool selected = ui->graphingView->selectedGraphs().size() > 0;
    const bool any = ui->graphingView->graphCount() > 0;
    menu->addSection(tr("Graph"));
    menu->addAction(tr("Add New Graph"), this, SLOT(addNewGraph()));
    menu->addAction(tr("Edit Selected Graph"), this, SLOT(editSelectedGraph()))->setEnabled(selected);
    menu->addAction(tr("Remove Selected Graph"), this, SLOT(removeSelectedGraph()))->setEnabled(selected);
    menu->addAction(tr("Remove All Graphs"), this, SLOT(removeAllGraphs()))->setEnabled(any);
    menu->addSeparator();
    menu->addAction(tr("Save Graph Image"), this, SLOT(saveGraphs()));
    menu->addAction(tr("Save Graph Definitions"), this, SLOT(saveDefinitions()));
    menu->addAction(tr("Load Graph Definitions"), this, SLOT(loadDefinitions()));
    menu->addAction(tr("Save Spreadsheet"), this, SLOT(saveSpreadsheet()));
    menu->addSection(tr("View"));
    QAction *follow = menu->addAction(tr("Follow End of Graph"), this, SLOT(toggleFollowMode()));
    follow->setCheckable(true);
    follow->setChecked(followGraphEnd);
    menu->addAction(tr("Reset View") + QStringLiteral("\tR"), this, SLOT(resetView()));
    menu->addAction(tr("Rescale to Data"), this, SLOT(rescaleToData()))->setEnabled(any);
    menu->addAction(tr("Zoom In") + QStringLiteral("\t+"), this, SLOT(zoomIn()));
    menu->addAction(tr("Zoom Out") + QStringLiteral("\t-"), this, SLOT(zoomOut()));
    QMenu *legend = menu->addMenu(tr("Legend"));
    // over the legend: its entries first
    if (ui->graphingView->legend->selectTest(pos, false) >= 0) menu->insertMenu(menu->actions().value(0), legend)->setText(tr("Legend"));
    legend->addAction(tr("Move to Top Left"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignLeft));
    legend->addAction(tr("Move to Top Center"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignHCenter));
    legend->addAction(tr("Move to Top Right"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignRight));
    legend->addAction(tr("Move to Bottom Right"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignBottom|Qt::AlignRight));
    legend->addAction(tr("Move to Bottom Left"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignBottom|Qt::AlignLeft));
    menu->popup(ui->graphingView->mapToGlobal(pos));
    return;
  }
#endif
  if (ui->graphingView->legend->selectTest(pos, false) >= 0) // context menu on legend requested
  {
    menu->addAction(tr("Move to top left"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignLeft));
    menu->addAction(tr("Move to top center"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignHCenter));
    menu->addAction(tr("Move to top right"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignTop|Qt::AlignRight));
    menu->addAction(tr("Move to bottom right"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignBottom|Qt::AlignRight));
    menu->addAction(tr("Move to bottom left"), this, SLOT(moveLegend()))->setData((int)(Qt::AlignBottom|Qt::AlignLeft));
  }
  else  // general context menu on graphs requested
  {
    menu->addAction(tr("Save graph image to file"), this, SLOT(saveGraphs()));
    menu->addAction(tr("Save graph definitions to file"), this, SLOT(saveDefinitions()));
    menu->addAction(tr("Load graph definitions from file"), this, SLOT(loadDefinitions()));
    menu->addAction(tr("Save spreadsheet of data"), this, SLOT(saveSpreadsheet()));
    QAction *act = menu->addAction(tr("Follow end of graph"), this, SLOT(toggleFollowMode()));
    act->setCheckable(true);
    act->setChecked(followGraphEnd);
    menu->addAction(tr("Add new graph"), this, SLOT(addNewGraph()));
    if (ui->graphingView->selectedGraphs().size() > 0)
    {
        menu->addSeparator();
        menu->addAction(tr("Edit selected graph"), this, SLOT(editSelectedGraph()));
        menu->addAction(tr("Remove selected graph"), this, SLOT(removeSelectedGraph()));
    }
    if (ui->graphingView->graphCount() > 0)
    {
        menu->addSeparator();
        menu->addAction(tr("Remove all graphs"), this, SLOT(removeAllGraphs()));
    }
    menu->addSeparator();
    menu->addAction(tr("Reset View"), this, SLOT(resetView()));
    if (ui->graphingView->graphCount() > 0)
    {
      menu->addAction(tr("Rescale to data"), this, SLOT(rescaleToData()));
    }
    menu->addAction(tr("Zoom In"), this, SLOT(zoomIn()));
    menu->addAction(tr("Zoom Out"), this, SLOT(zoomOut()));
  }

  menu->popup(ui->graphingView->mapToGlobal(pos));
}

void GraphingWindow::saveGraphs()
{
    QFileDialog dialog(this);
    QSettings settings;

    QStringList filters;
    filters.append(QString(tr("PDF Files (*.pdf)")));
    filters.append(QString(tr("PNG Files (*.png)")));
    filters.append(QString(tr("JPEG Files (*.jpg)")));

    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilters(filters);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDirectory(settings.value("Graphing/LoadSaveDirectory", dialog.directory().path()).toString());

    if (dialog.exec() == QDialog::Accepted)
    {
        QString filename = dialog.selectedFiles().constFirst();
        settings.setValue("Graphing/LoadSaveDirectory", dialog.directory().path());

        if (dialog.selectedNameFilter() == filters[0])
        {
            if (!filename.contains('.')) filename += ".pdf";
            ui->graphingView->savePdf(filename, 0, 0);
        }
        if (dialog.selectedNameFilter() == filters[1])
        {
            if (!filename.contains('.')) filename += ".png";
            ui->graphingView->savePng(filename, 0, 0);
        }
        if (dialog.selectedNameFilter() == filters[2])
        {
            if (!filename.contains('.')) filename += ".jpg";
            ui->graphingView->saveJpg(filename, 0, 0);
        }
    }
}

void GraphingWindow::saveSpreadsheet()
{
    QFileDialog dialog(this);
    QSettings settings;

    QStringList filters;
    filters.append(QString(tr("Spreadsheet (*.csv)")));

    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilters(filters);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDirectory(settings.value("Graphing/LoadSaveDirectory", dialog.directory().path()).toString());

    if (dialog.exec() == QDialog::Accepted)
    {
        QString filename = dialog.selectedFiles().constFirst();
        settings.setValue("Graphing/LoadSaveDirectory", dialog.directory().path());

        if (!filename.contains('.')) filename += ".csv";

        QFile outFile(filename);

        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
            return;

        /*
         * save some data
         * The problem here is that we've got X number of graphs that all have different
         * timestamps but a spreadsheet would be best if each graph were taken at the same slice
         * such that you have a list of slices with the value of each graph at that slice.
         *
         * But, for now export each graph in turn with the proper timestamp for each piece of data
         * and a reference for which graph it came from. This is better than nothing.
        */

        // web-savvycan: from the plot's own data (there is no second copy of the points any more). Older parts of a
        // long graph are its min/max envelope (boundGraph()), so their rows are the envelope's. Graphs with fewer
        // than two points are left out (they crashed this before).
        struct Series { QString name; QSharedPointer<QCPGraphDataContainer> data; int index; };
        QList<Series> series;
        for (const GraphParams &graph : graphParams)
            if (graph.ref && graph.ref->data()->size() >= 2) series.append(Series{graph.graphName, graph.ref->data(), 0});
        if (series.isEmpty())
        {
            outFile.close();
            return;
        }

        double xMin = std::numeric_limits<double>::max(),
               xMax = std::numeric_limits<double>::lowest();
        int maxCount = 0;
        for (const Series &s : series) {
            xMin = std::min(xMin, s.data->constBegin()->key);
            xMax = std::max(xMax, (s.data->constEnd() - 1)->key);
            maxCount = std::max(maxCount, s.data->size());
        }
        //The idea now is to iterate from xMin to xMax slicing all graphs up into MaxCount slices.
        //But, actually, don't visit actual xMin or xMax, inset from there by one slice. Then, if
        //a given graph doesn't exist there use the value from the nearest place that does exist.
        double xSize = xMax - xMin;
        double sliceSize = xSize / ((double)maxCount);
        double equivValue = sliceSize / 100.0;

        outFile.write("TimeStamp");
        for (const Series &s : series) {
            outFile.putChar(',');
            outFile.write(s.name.toUtf8());
        }
        outFile.write("\n");

        for (int j = 1; j < (maxCount - 1); j++)
        {
            double currentX = xMin + (j * sliceSize);
            outFile.write(QString::number(currentX, 'f').toUtf8());
            for (Series &s : series)
            {
                const int count = s.data->size();
                auto key = [&s](int i) { return s.data->at(i)->key; };
                auto val = [&s](int i) { return s.data->at(i)->value; };
                double value = 0.0;

                // move cursor to last sample before currentX
                while (s.index + 1 < count && key(s.index + 1) < currentX) s.index++;
                const int i = s.index;

                //1: we're at the beginning for this graph but the slice is before this graph even starts
                if (i == 0 && key(0) > currentX) value = val(0);
                //2: The opposite, we're at the end of this graph but the slices keep going
                else if (i >= count - 1) value = val(count - 1);
                //3: the slice is right near the current value we're at for this graph
                else if (fabs(key(i) - currentX) < equivValue) value = val(i);
                //4: the slice is right next to the next value for this graph
                else if (fabs(key(i + 1) - currentX) < equivValue) value = val(i + 1);
                //5: it's somewhere in between two values for this graph
                else
                {
                    const double span = key(i + 1) - key(i);
                    value = span > 0 ? Utility::Lerp(val(i), val(i + 1), (currentX - key(i)) / span) : val(i);
                }
                outFile.putChar(',');
                outFile.write(QString::number(value).toUtf8());
            }
            outFile.write("\n");
        }

        outFile.close();
    }

}

void GraphingWindow::saveDefinitions()
{
    QFileDialog dialog(this);
    QSettings settings;

    QStringList filters;
    filters.append(QString(tr("Graph definition (*.gdf)")));

    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilters(filters);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDirectory(settings.value("Graphing/LoadSaveDirectory", dialog.directory().path()).toString());

    if (dialog.exec() == QDialog::Accepted)
    {
        QString filename = dialog.selectedFiles().constFirst();
        settings.setValue("Graphing/LoadSaveDirectory", dialog.directory().path());

        if (!filename.contains('.')) filename += ".gdf";

        QFile outFile(filename);

        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text))
            return;

        QList<GraphParams>::iterator iter;
        for (iter = graphParams.begin(); iter != graphParams.end(); ++iter)
        {
            outFile.write("Z,");
            outFile.write(QString::number(iter->ID, 16).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->mask, 16).toUtf8());
            outFile.putChar(',');
            if (iter->intelFormat) outFile.write(QString::number(iter->startBit).toUtf8());
                else outFile.write(QString::number(iter->startBit * -1).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->numBits).toUtf8());
            outFile.putChar(',');
            if (iter->isSigned) outFile.putChar('Y');
                else outFile.putChar('N');
            outFile.putChar(',');
            outFile.write(QString::number(iter->bias).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->scale).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->stride).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->bus).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->lineColor.red()).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->lineColor.green()).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->lineColor.blue()).toUtf8());
            outFile.putChar(',');
            outFile.write(iter->graphName.toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->fillColor.red()).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->fillColor.green()).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->fillColor.blue()).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->fillColor.alpha()).toUtf8());
            outFile.putChar(',');
            if (iter->drawOnlyPoints) outFile.putChar('Y');
                else outFile.putChar('N');
            outFile.putChar(',');
            outFile.write(QString::number(iter->pointType).toUtf8());
            outFile.putChar(',');
            outFile.write(QString::number(iter->lineWidth).toUtf8());
            if (iter->associatedSignal)
            {
                outFile.putChar(',');
                outFile.write(iter->associatedSignal->parentMessage->name.toUtf8());
                outFile.putChar(',');
                outFile.write(iter->associatedSignal->name.toUtf8());
            }
            outFile.putChar(',');
            outFile.write(QString::number(iter->frameLen).toUtf8());

            outFile.write("\n");
        }
        outFile.close();
    }
}

void GraphingWindow::loadDefinitions()
{
    QFileDialog dialog;
    QSettings settings;

    QStringList filters;
    filters.append(QString(tr("Graph definition (*.gdf)")));

    if (dbcHandler == nullptr) return;
    if (dbcHandler->getFileCount() == 0) dbcHandler->createBlankFile();

    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setNameFilters(filters);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setDirectory(settings.value("Graphing/LoadSaveDirectory", dialog.directory().path()).toString());

    if (dialog.exec() == QDialog::Accepted)
    {
        QString filename = dialog.selectedFiles().constFirst();
        settings.setValue("Graphing/LoadSaveDirectory", dialog.directory().path());

        QFile inFile(filename);
        QByteArray line;

        if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text))
            return;

        while (!inFile.atEnd()) {
            line = inFile.readLine().simplified();
            if (line.length() > 2)
            {
                GraphParams gp;

                QList<QByteArray> tokens = line.split(',');

                gp.associatedSignal = nullptr; //might not be saved in the graph definition so default it to nothing

                //should probably do better at merging all the code that is the same between all these formats instead of duplication...
                if (tokens[0] == "Z") //very newest format, adds ability to set bus number
                {
                    gp.ID = tokens[1].toUInt(nullptr, 16);
                    gp.mask = tokens[2].toULongLong(nullptr, 16);
                    gp.startBit = tokens[3].toInt();
                    if (gp.startBit < 0) {
                        gp.intelFormat = false;
                        gp.startBit *= -1;
                    }
                    else gp.intelFormat = true;
                    gp.numBits = tokens[4].toInt();
                    if (tokens[5] == "Y") gp.isSigned = true;
                        else gp.isSigned = false;
                    gp.bias = tokens[6].toFloat();
                    gp.scale = tokens[7].toFloat();
                    gp.stride = tokens[8].toInt();
                    gp.bus = tokens[9].toInt();

                    gp.lineColor.setRed( tokens[10].toInt() );
                    gp.lineColor.setGreen( tokens[11].toInt() );
                    gp.lineColor.setBlue( tokens[12].toInt() );
                    if (tokens.length() > 13)
                        gp.graphName = tokens[13];
                    else
                        gp.graphName = QString();
                   if (tokens.length() > 20) //even newer format with extra graph formatting options
                   {
                       gp.fillColor.setRed( tokens[14].toInt() );
                       gp.fillColor.setGreen( tokens[15].toInt() );
                       gp.fillColor.setBlue( tokens[16].toInt() );
                       gp.fillColor.setAlpha( tokens[17].toInt() );
                       if (tokens[18] == "Y") gp.drawOnlyPoints = true;
                       else gp.drawOnlyPoints = false;
                       gp.pointType = tokens[19].toInt();
                       gp.lineWidth = tokens[20].toInt();
                   }
                   if (tokens.length() > 22)
                   {
                       DBC_MESSAGE *msg = dbcHandler->findMessage(gp.ID);
                       if (msg)
                       {
                            gp.associatedSignal = msg->sigHandler->findSignalByName(tokens[22]);
                       }
                       else qDebug() << "Couldn't find the message by name! " << tokens[21] << "  " << tokens[22];
                       if (tokens.length() > 23) gp.frameLen = tokens[23].toInt();
                   }
                   else if (tokens.length() > 21)
                   {
                       gp.frameLen = tokens[21].toInt();
                   }

                   createGraph(gp, true);
                }
                else if (tokens[0] == "X") //second newest format based around signals
                {
                    gp.ID = tokens[1].toUInt(nullptr, 16);
                    gp.mask = tokens[2].toULongLong(nullptr, 16);
                    gp.startBit = tokens[3].toInt();
                    if (gp.startBit < 0) {
                        gp.intelFormat = false;
                        gp.startBit *= -1;
                    }
                    else gp.intelFormat = true;
                    gp.numBits = tokens[4].toInt();
                    if (tokens[5] == "Y") gp.isSigned = true;
                        else gp.isSigned = false;
                    gp.bias = tokens[6].toFloat();
                    gp.scale = tokens[7].toFloat();
                    gp.stride = tokens[8].toInt();
                    gp.bus = -1;

                    gp.lineColor.setRed( tokens[9].toInt() );
                    gp.lineColor.setGreen( tokens[10].toInt() );
                    gp.lineColor.setBlue( tokens[11].toInt() );
                    if (tokens.length() > 12)
                        gp.graphName = tokens[12];
                    else
                        gp.graphName = QString();
                   if (tokens.length() > 19) //even newer format with extra graph formatting options
                   {
                       gp.fillColor.setRed( tokens[13].toInt() );
                       gp.fillColor.setGreen( tokens[14].toInt() );
                       gp.fillColor.setBlue( tokens[15].toInt() );
                       gp.fillColor.setAlpha( tokens[16].toInt() );
                       if (tokens[17] == "Y") gp.drawOnlyPoints = true;
                       else gp.drawOnlyPoints = false;
                       gp.pointType = tokens[18].toInt();
                       gp.lineWidth = tokens[19].toInt();
                   }
                   if (tokens.length() > 21)
                   {
                       DBC_MESSAGE *msg = dbcHandler->findMessage(gp.ID);
                       if (msg)
                       {
                            gp.associatedSignal = msg->sigHandler->findSignalByName(tokens[21]);
                       }
                       else qDebug() << "Couldn't find the message by name! " << tokens[20] << "  " << tokens[21];
                   }

                   createGraph(gp, true);
                }
                else //one of the two older formats then
                {
                    gp.ID = tokens[0].toUInt(nullptr, 16);
                    gp.bus = -1;
                    if (tokens[1] == "S") //old signal based graph definition
                    {
                        //tokens[2] is the signal name. Need to use the message ID and this name to look it up
                        DBC_MESSAGE *msg = dbcHandler->getFileByIdx(0)->messageHandler->findMsgByID(gp.ID);
                        if (msg != nullptr)
                        {
                            DBC_SIGNAL *sig = msg->sigHandler->findSignalByName(tokens[2]);
                            if (sig)
                            {
                                gp.mask = 0xFFFFFFFF;
                                gp.bias = (float)sig->bias;
                                gp.lineColor.setRed(tokens[3].toInt());
                                gp.lineColor.setGreen(tokens[4].toInt());
                                gp.lineColor.setBlue(tokens[5].toInt());
                                gp.graphName = sig->name;
                                gp.intelFormat = sig->intelByteOrder;
                                if (sig->valType == SIGNED_INT) gp.isSigned = true;
                                    else gp.isSigned = false;
                                gp.numBits = sig->signalSize;
                                gp.scale = (float)sig->factor;
                                gp.startBit = sig->startBit;
                                gp.stride = 1;
                                createGraph(gp, true);
                            }
                        }
                    }
                    else //old standard graph definition
                    {
                        //hard part - this all changed drastically
                        //the difference between intel and motorola format is whether
                        //start is larger than end byte or not.
                        uint64_t oldMask = tokens[1].toULongLong(nullptr, 16);
                        int oldStart = tokens[2].toInt();
                        int oldEnd = tokens[3].toInt();

                        if (oldEnd > oldStart) //motorola / big endian - hell...
                        {
                            gp.intelFormat = false;
                            //for now just naively use the entire bytes called for.
                            gp.startBit = 8 * oldStart + 7;
                            gp.numBits = (oldEnd - oldStart + 1) * 8;
                        }
                        else if (oldStart > oldEnd) //intel / little endian - easiest of multi-byte types
                        {
                            //have to find both ends. start bit is somewhere in oldEnd and last bit is somewhere in
                            //oldStart.

                            gp.intelFormat = true;

                            //start by setting a safe default if nothing else pans out.
                            gp.startBit = 8 * oldEnd;

                            int numBytes = oldStart - oldEnd + 1;
                            gp.numBits = numBytes * 8;

                            for (int b = 0; b < 8; b++)
                            {
                                if (oldMask & (1ull << b))
                                {
                                    gp.startBit = (8 * oldEnd) + b;
                                    break;
                                }
                            }

                            for (int c = 7; c >= 0; c--)
                            {
                                if ( oldMask & (1ull << (((numBytes - 1) * 8) + c)) )
                                {
                                    gp.numBits -= (7-c);
                                    break;
                                }
                            }
                        }
                        else //within a single byte - easier than the above two by a bit - always use intel format for this
                        {
                            gp.intelFormat = true;
                            oldMask = oldMask & 0xFF; //only this part matters
                            //for intel format we give startbit as the lowest bit number in the signal
                            //we can find that by going backward from bit 0 to 7 and picking the first bit that is 1.
                            //that's our start bit (+ 8*oldStart)
                            //set default first in case the rest falls through
                            gp.startBit = 8 * oldStart;
                            gp.numBits = 8;
                            for (int b = 0; b < 8; b++)
                            {
                                if (oldMask & (1ull << b))
                                {
                                    gp.startBit = 8 * oldStart + b;
                                    gp.numBits = 8 - b;
                                    break;
                                }
                            }
                        }

                        //the rest is easy stuff
                        if (tokens[4] == "Y") gp.isSigned = true;
                            else gp.isSigned = false;
                        gp.bias = tokens[5].toFloat();
                        gp.scale = tokens[6].toFloat();
                        gp.stride = tokens[7].toInt();
                        gp.lineColor.setRed(tokens[8].toInt());
                        gp.lineColor.setGreen(tokens[9].toInt());
                        gp.lineColor.setBlue(tokens[10].toInt());
                        if (tokens.length() > 11)
                            gp.graphName = tokens[11];
                        else
                            gp.graphName = QString();
                        createGraph(gp, true);
                    }
                }
            }
        }
        inFile.close();
    }
}

void GraphingWindow::showParamsDialog(int idx = -1)
{
    dbcHandler = DBCHandler::getReference();

    NewGraphDialog *thisDialog = new NewGraphDialog(dbcHandler, this);
    thisDialog->setFrames(modelFrames); // web-savvycan: the bit grid covers the ID's frame length (CAN FD)

    if (idx > -1)
    {
        thisDialog->setParams(graphParams[idx]);
    }
    else thisDialog->clearParams();

    if (thisDialog->exec() == QDialog::Accepted)
    {
        if (idx > -1) //if there was an existing graph then delete it
        {
            graphParams.removeAt(idx);
            ui->graphingView->removeGraph(idx);
        }
        //create a new graph with the returned parameters.
        GraphParams params;
        thisDialog->getParams(params);
        createGraph(params);
    }
    delete thisDialog;
}

void GraphingWindow::addNewGraph()
{
    showParamsDialog(-1);
}

bool GraphingWindow::addNewGraphPrefilled(GraphParams params)
{
    NewGraphDialog *thisDialog = new NewGraphDialog(DBCHandler::getReference(), this);
    thisDialog->setFrames(modelFrames);
    thisDialog->clearParams();
    thisDialog->setParams(params);
    const bool ok = thisDialog->exec() == QDialog::Accepted;
    if (ok)
    {
        GraphParams made;
        thisDialog->getParams(made);
        createGraph(made);
    }
    delete thisDialog;
    return ok;
}

void GraphingWindow::appendToGraph(GraphParams &params, CommFrame &frame, QVector<double> &x, QVector<double> &y)
{
    params.strideSoFar++;
    if (params.strideSoFar >= params.stride)
    {
        params.strideSoFar = 0;
        int64_t tempVal; //64 bit temp value.
        tempVal = Utility::processIntegerSignal(frame.payload(), params.startBit, params.numBits, params.intelFormat, params.isSigned); //& params.mask;
        double xVal, yVal;
        if (Utility::timeStyle == TS_SECONDS)
        {
            xVal = ((double)(frame.timeStamp().microSeconds()) / 1000000.0 - params.xbias);
        }
        else if (Utility::timeStyle == TS_CLOCK)
        {
            QDateTime dt = QDateTime::fromMSecsSinceEpoch((frame.timeStamp().microSeconds() / 1000) - params.xbias);
            xVal = (dt.time().msec()/1000.0 + dt.time().second() + dt.time().minute() * 60 + dt.time().hour() * 3600);
        }
        else
        {
            xVal = (frame.timeStamp().microSeconds() - params.xbias);
        }

        //there really is no way to set a graphable item as being stored as a float unless it was an actual DBC signal
        //So, if we have a DBC signal associated then use that, otherwise try to turn the above integer calculation into
        //a final output by using the scale and bias.
        if (params.associatedSignal)
        {
            //if for some reason the processAsDouble fails we'll fall back on manual approach
            if (!params.associatedSignal->processAsDouble(frame, yVal)) yVal = (tempVal * params.scale) + params.bias;
        }
        else yVal = (tempVal * params.scale) + params.bias;

        x.append(xVal);
        y.append(yVal);
        params.samples++;

        //now see if we've got to do anything with the brackets and labels for value table stuff
        QString tempStr;
        if (params.associatedSignal)
        {
            bool isValid = params.associatedSignal->getValueString(tempVal, tempStr);
            if (isValid)
            {
                //we have a graph with associated signal and we could interpret it. So, see what we need to do
                if (tempStr == params.prevValStr) //still same value, update bracket only
                {
                    if (params.lastBracket) params.lastBracket->right->setCoords(xVal, params.prevValLocation.y());
                }
                else //changed. See if this is the first value or if we're merely starting another one
                {
                    //a quick check for whether this is the first value or not.
                    if (params.prevValLocation == QPointF(0,0))
                    {
                        params.prevValLocation = QPointF(xVal, yVal);
                        //params.prevValStr = tempStr;
                        //params.prevValTable = tempVal;
                    }
                    else //wasn't the same so complete the previous span and start a new one.
                    {
                        params.prevValTable = tempVal;
                        params.prevValLocation = QPointF(xVal, yVal);
                        params.prevValStr = tempStr;

                        QCPItemBracket *bracket = new QCPItemBracket(ui->graphingView);
                        bracket->left->setCoords(params.prevValLocation);
                        bracket->right->setCoords(params.prevValLocation);
                        bracket->setLength(12);
                        params.lastBracket = bracket;
                        params.brackets.append(bracket);
                        // add text label for this value table entry
                        QCPItemText *valueText = new QCPItemText(ui->graphingView);
                        valueText->position->setParentAnchor(bracket->center);
                        valueText->position->setCoords(0, -10.0); // move 10 pixels to the top from bracket center anchor
                        valueText->setPositionAlignment(Qt::AlignBottom|Qt::AlignHCenter);
                        valueText->setText(tempStr);
                        qDebug() << "JiggaWatts: " << tempStr;
                        valueText->setFont(QFont(font().family(), 10));
                        params.bracketTexts.append(valueText);
                        trimBrackets(params);
                    }
                }
            }
        }
    }
}

// web-savvycan: one bucket of the envelope from the points [from, to) (samples, or buckets being merged): two points,
// at the first and the last time of the range, carrying its smallest and largest value in the order they came. So the
// buckets tile the time axis exactly (the first and last time of the session stay) and every extreme stays on the graph.
static void appendBucket(QVector<QCPGraphData> &out, QCPGraphDataContainer::const_iterator from,
                         QCPGraphDataContainer::const_iterator to)
{
    QCPGraphDataContainer::const_iterator lo = from, hi = from;
    for (QCPGraphDataContainer::const_iterator it = from + 1; it < to; ++it)
    {
        if (it->value < lo->value) lo = it;
        if (it->value > hi->value) hi = it;
    }
    const bool lowFirst = lo <= hi;
    out.append(QCPGraphData(from->key, lowFirst ? lo->value : hi->value));
    out.append(QCPGraphData((to - 1)->key, lowFirst ? hi->value : lo->value));
}

/*
 * web-savvycan: bounded graph storage (G6, RESOLVE.md stage 2). A graph's points are, in time order,
 *   [ envelope: params.envelopePoints points, 2 per bucket of params.bucketSamples samples | the newest samples ]
 * Once more than kRecentPoints + kFoldPoints samples are exact, the oldest of them (whole buckets) are folded into
 * the envelope, leaving the newest kRecentPoints exact. When the envelope would pass kEnvelopePoints, neighbouring
 * buckets are merged (half the points, buckets of twice the samples) first. So a graph never holds more than
 * kMaxPoints points (plus one update's worth) and still spans the whole session. Each fold copies at most kMaxPoints
 * points once per kFoldPoints new samples: amortised O(1) per sample. Zoomed out, QCustomPlot's adaptive sampling
 * draws the min and max of each pixel column from these points (QCPGraph::getOptimizedLineData).
 */
void GraphingWindow::boundGraph(GraphParams &params)
{
    if (!params.ref) return;
    QSharedPointer<QCPGraphDataContainer> data = params.ref->data();
    const int size = data->size();
    const int env = qBound(0, params.envelopePoints, size) & ~1;
    const int excess = size - env - kRecentPoints; // exact samples older than the newest kRecentPoints
    if (excess < kFoldPoints) return;

    int per = qMax(params.bucketSamples, kFirstBucketSamples);
    int group = 1; // old buckets that become one
    int buckets = env / 2;
    while (buckets + excess / per > kEnvelopePoints / 2 && per < (1 << 28))
    {
        buckets = (buckets + 1) / 2;
        per *= 2;
        group *= 2;
    }
    const int fold = (excess / per) * per; // whole buckets only; the rest stays exact
    if (fold == 0 && group == 1) return;

    QVector<QCPGraphData> out;
    out.reserve(kMaxPoints + kFoldPoints / 4); // room for the appends until the next fold: no reallocation
    const QCPGraphDataContainer::const_iterator begin = data->constBegin();
    for (int i = 0; i < env; i += 2 * group)
        appendBucket(out, begin + i, begin + qMin(env, i + 2 * group));
    for (int i = env; i < env + fold; i += per)
        appendBucket(out, begin + i, begin + i + per);
    const int envelope = int(out.size());
    std::copy(begin + env + fold, data->constEnd(), std::back_inserter(out));

    data->set(out, true);
    params.envelopePoints = envelope;
    params.bucketSamples = per;
}

// web-savvycan: a value-table signal adds a bracket and a label (two QCustomPlot items, drawn on every replot) at each
// change of its value; keep the newest kMaxBrackets (G5).
void GraphingWindow::trimBrackets(GraphParams &params)
{
    while (params.brackets.count() > kMaxBrackets)
    {
        QCPItemBracket *bracket = params.brackets.takeFirst();
        if (!params.bracketTexts.isEmpty()) ui->graphingView->removeItem(params.bracketTexts.takeFirst()); // anchored to it
        if (params.lastBracket == bracket) params.lastBracket = nullptr;
        ui->graphingView->removeItem(bracket);
    }
}

void GraphingWindow::createGraph(GraphParams &params, bool createGraphParam)
{
    int64_t tempVal = 0; //64 bit temp value.
    double yminval=10000000.0, ymaxval = -1000000.0;
    double xminval=10000000000.0, xmaxval = -10000000000.0;
    GraphParams *refParam = &params;
    QString tempStr;
    double x{}, y{};

    qDebug() << "New Graph ID: " << params.ID;
    qDebug() << "Start bit: " << params.startBit;
    qDebug() << "Data length: " << params.numBits;
    qDebug() << "Intel Mode: " << params.intelFormat;
    qDebug() << "Signed: " << params.isSigned;
    qDebug() << "Mask: " << params.mask;

    // web-savvycan: one pass over the frame list, without copying the matching frames (the old frameCache, kept until
    // the next graph) or the points (the old GraphParams x/y): the points go into the plot's own container and
    // boundGraph() bounds them (G6). Every stride-th matching frame is graphed.
    const int stride = qMax(1, params.stride);
    auto matches = [&params](const CommFrame &f) {
        return f.frameId() == params.ID && f.isDataFrame()
            && (params.bus == -1 || params.bus == f.getBus())
            && (params.frameLen == -1 || params.frameLen == f.payload().length());
    };
    const qsizetype frameCount = modelFrames->count();
    // web-savvycan: the newest frames the window hasn't been told about yet are graphed by updatedFrames() when the
    // next GUI tick announces them (framesUpdated(n): the last n frames); taking them here too graphed them twice
    // (a graph made on a live bus; every graph open when a file is loaded).
    const CommFrameModel *model = MainWindow::getReference() ? MainWindow::getReference()->getCommFrameModel() : nullptr;
    const qsizetype announced = qMax<qsizetype>(0, frameCount - (model ? model->unannouncedFrames() : 0));
    // value-table brackets only for a graph of more than one point (as before)
    qsizetype matched = 0;
    if (params.associatedSignal)
        for (qsizetype i = 0; i < announced && matched < 2 * stride; i++)
            if (matches(modelFrames->at(i))) matched++;
    const bool valueBrackets = params.associatedSignal && matched >= 2 * stride;

    QVector<QCPGraphData> points;
    params.envelopePoints = 0;
    params.bucketSamples = kFirstBucketSamples;

    int sBit = params.startBit;
    int bits = params.numBits;
    bool intelFormat = params.intelFormat;
    bool isSigned = params.isSigned;

    auto addPoint = [&](const CommFrame &frame)
    {
        if (params.associatedSignal)
        {
            //skip all the rest of the stuff in this loop and don't add this to the graph if this signal isn't in this frame
            if (!params.associatedSignal->isSignalInMessage(frame)) return;
        }
        tempVal = Utility::processIntegerSignal(frame.payload(), sBit, bits, intelFormat, isSigned); //& params.mask;

        if (params.associatedSignal)
        {
            //if for some reason the processAsDouble fails we'll fall back on manual approach
            if (!params.associatedSignal->processAsDouble(frame, y))
                y = (tempVal * params.scale) + params.bias;
        }
        else y = (tempVal * params.scale) + params.bias;

        if (Utility::timeStyle == TS_SECONDS)
        {
            x = (frame.timeStamp().microSeconds()) / 1000000.0;
        }
        else if (Utility::timeStyle == TS_CLOCK)
        {
            QDateTime dt = QDateTime::fromMSecsSinceEpoch((frame.timeStamp().microSeconds() / 1000) - params.xbias);
            x = (dt.time().msecsSinceStartOfDay() / 1000.0);
        }
        else
        {
            x = frame.timeStamp().microSeconds();
        }

        points.append(QCPGraphData(x, y));

        if (valueBrackets)
        {
            bool isValid = params.associatedSignal->getValueString(tempVal, tempStr);
            if (isValid)
            {
                if (params.prevValLocation == QPointF(0,0)) {
                    params.prevValLocation = QPointF(x, y);
                    params.prevValStr = tempStr;
                    params.prevValTable = 0;
                }
                if (tempVal != params.prevValTable)
                {
                    //Adding a bracket is a neat idea but you can't do that unless:
                    //1. you wait until the value changes again so you can put the bracket where it belongs or
                    //2. you constantly update the bracket in size then relocate the text too to match.
                    //since this code runs at the beginning of a graph operation it could center the bracket
                    //but supporting this all in realtime updating code is a bit more complicated.
                    // add the bracket at the top:
                    QCPItemBracket *bracket = new QCPItemBracket(ui->graphingView);
                    bracket->left->setCoords(params.prevValLocation);
                    bracket->right->setCoords(x, params.prevValLocation.y());
                    bracket->setLength(12);
                    params.brackets.append(bracket);

                    // add text label for this value table entry
                    QCPItemText *valueText = new QCPItemText(ui->graphingView);
                    valueText->position->setParentAnchor(bracket->center);
                    valueText->position->setCoords(0, -10.0); // move 10 pixels to the top from bracket center anchor
                    valueText->setPositionAlignment(Qt::AlignBottom|Qt::AlignHCenter);
                    valueText->setText(params.prevValStr);
                    valueText->setFont(QFont(font().family(), 10));
                    params.bracketTexts.append(valueText);
                    params.prevValLocation = QPointF(x, y);
                    params.prevValStr = tempStr;
                    params.lastBracket = bracket;
                    trimBrackets(params);
                }
                params.prevValTable = tempVal;
            }
        }

        if (y < yminval) yminval = y;
        if (y > ymaxval) ymaxval = y;
        if (x < xminval) xminval = x;
        if (x > xmaxval) xmaxval = x;
    };

    qsizetype n = 0;
    for (qsizetype i = 0; i < announced; i++)
    {
        const CommFrame thisFrame = modelFrames->at(i);
        if (!matches(thisFrame)) continue;
        if (n++ % stride == 0) addPoint(thisFrame);
    }
    for (qsizetype i = announced; i < frameCount && n == 0; i++) // frames on their way count as data
        if (matches(modelFrames->at(i))) n++;

    //to fix weirdness where a graph that has no data won't be able to be edited, selected, or deleted properly
    //we'll check for the condition that there is nothing to graph and add a single dummy frame
    //that has all data bytes = 0. This allows the graph to be edited and deleted. No idea why you can't otherwise.
    if (n == 0)
    {
        CommFrame dummy;
        dummy.setFrameId(params.ID);
        dummy.setBus(0);
        dummy.setPayload(QByteArray(8, 0));
        dummy.setFrameType(CommFrame::CANDataFrame);
        addPoint(dummy);
        params.placeholder = true;
    }
    else params.placeholder = false;
    const int numEntries = int(points.size());
    params.samples = numEntries;

    if (params.prevValLocation != QPointF(0,0))
    {
        QCPItemBracket *bracket = new QCPItemBracket(ui->graphingView);
        bracket->left->setCoords(params.prevValLocation);
        bracket->right->setCoords(x, params.prevValLocation.y());
        bracket->setLength(12);

        // add text label for this value table entry
        QCPItemText *valueText = new QCPItemText(ui->graphingView);
        valueText->position->setParentAnchor(bracket->center);
        valueText->position->setCoords(0, -10.0); // move 10 pixels to the top from bracket center anchor
        valueText->setPositionAlignment(Qt::AlignBottom|Qt::AlignHCenter);
        valueText->setText(params.prevValStr);
        valueText->setFont(QFont(font().family(), 10));
        params.prevValLocation = QPointF(x, y);
        params.prevValStr = tempStr;
        params.prevValTable = tempVal;
        params.lastBracket = bracket;
    }

    if (numEntries == 0)
    {
        yminval = -128.0;
        ymaxval = 128.0;
        xminval = 0;
        xmaxval = 100;
    }

    params.xbias = 0;

    ui->graphingView->addGraph();
    params.ref = ui->graphingView->graph();
    if (createGraphParam)
    {
        graphParams.append(params);
        refParam = &graphParams.last();
    }

    selDecorator = new QCPSelectionDecorator(); //this has to be a pointer as it is freed internally to qcustomplot classes
    selDecorator->setBrush(Qt::NoBrush);
    selDecorator->setPen(selectedPen);
    ui->graphingView->graph()->setSelectionDecorator(selDecorator);

    if (params.graphName == nullptr || params.graphName.length() == 0)
    {
        params.graphName = QString("0x") + QString::number(params.ID, 16) + ":" + QString::number(params.startBit);
        params.graphName += "-" + QString::number(params.numBits);
    }
    ui->graphingView->graph()->setName(params.graphName);
    ui->graphingView->graph()->setProperty("id", params.ID);

    // frames come in arrival order: sorted unless the times jumped back
    const bool sorted = std::is_sorted(points.cbegin(), points.cend(),
                                       [](const QCPGraphData &a, const QCPGraphData &b) { return a.key < b.key; });
    ui->graphingView->graph()->data()->set(points, sorted);
    points = QVector<QCPGraphData>(); // the container holds the only reference now
    boundGraph(*refParam);
    trimBrackets(*refParam);
    ui->graphingView->graph()->setAdaptiveSampling(true); // QCustomPlot's per-pixel min/max when zoomed out (the default)

    ui->graphingView->graph()->setScatterStyle(QCPScatterStyle((QCPScatterStyle::ScatterShape)params.pointType));

    if (params.drawOnlyPoints) ui->graphingView->graph()->setLineStyle(QCPGraph::lsNone); //Draw only the points, no connections, no fills
    else
    {
        ui->graphingView->graph()->setLineStyle(QCPGraph::lsLine); //connect points with lines
    }

    QPen graphPen;
    graphPen.setColor(params.lineColor);
    graphPen.setWidth(params.lineWidth);
    ui->graphingView->graph()->setPen(graphPen);
    if (params.fillColor.alpha() > 0) //only if there is some opacity will we set up a fill brush
    {
        qDebug() << "Drawing filled graph";
        QBrush fillBrush;
        fillBrush.setColor(params.fillColor);
        fillBrush.setStyle(Qt::SolidPattern);
        ui->graphingView->graph()->setBrush(fillBrush);
    }

    double xRange = (xmaxval - xminval);
    double yRange = (ymaxval - yminval);
    double xMid = xminval + (xRange / 2.0);
    double yMid = yminval + (yRange / 2.0);

    //creates a slightly larger view than the actual boundary values to give some padding
    xminval = xMid - (xRange / 1.95);
    xmaxval = xMid + (xRange / 1.95);
    yminval = yMid - (yRange / 1.8);
    ymaxval = yMid + (yRange / 1.80);

    qDebug() << "xmin: " << xminval;
    qDebug() << "xmax: " << xmaxval;
    qDebug() << "ymin: " << yminval;
    qDebug() << "ymax: " << ymaxval;

    if (needScaleSetup && numEntries > 0) // web-savvycan: no points yet (its frames are on their way): see updatedFrames()
    {
        needScaleSetup = false;
        ui->graphingView->xAxis->setRange(xminval, xmaxval);        
        ui->graphingView->axisRect()->setupFullAxesBox();
    }
    //always recalculate Y range so that new graphs actually show up in view
    ui->graphingView->yAxis->setRange(yminval, ymaxval);

    ui->graphingView->replot();

    actRemoveAll->setEnabled(ui->graphingView->graphCount() > 0);
    actRescale->setEnabled(ui->graphingView->graphCount() > 0);
}

void GraphingWindow::moveLegend()
{
    qDebug() << "moveLegend";
    if (QAction* contextAction = qobject_cast<QAction*>(sender())) // make sure this slot is really called by a context menu action, so it carries the data we need
    {
        bool ok;
        int dataInt = contextAction->data().toInt(&ok);
        if (ok)
        {
            ui->graphingView->axisRect()->insetLayout()->setInsetAlignment(0, (Qt::Alignment)dataInt);
            ui->graphingView->replot();
        }
    }
}

GraphParams::GraphParams()
{
    ID = 0;
    startBit = 1;
    numBits = 1;
    intelFormat = false;
    isSigned = false;
    mask = 0xFFFFFFFFFFFFFFFFULL;
    bias = 0;
    scale = 1;
    stride = 1;
    strideSoFar = 1;
    bus = -1;
    frameLen = -1;
    lineColor = Theme::isDark() ? QColor(0xe0, 0xe0, 0xe0) : QColor(0, 0, 0); // web-savvycan: readable in dark
    fillColor = QColor(255,255,255,0);
    lineWidth = 1;
    drawOnlyPoints = false;
    pointType = 0;
    ref = nullptr;
    associatedSignal = nullptr;
    graphName = "default";
    envelopePoints = 0;
    bucketSamples = GraphingWindow::kFirstBucketSamples;
    samples = 0;
    xbias = 0;
    prevValTable = 9999999999;
    prevValLocation = QPointF(0,0);
    prevValStr = "";
    lastBracket = nullptr;
}

QColor GraphParams::randomLineColor()
{
    //using 160 instead of 255 so that colors are always at least a little dark
    // web-savvycan: ... on light; from the light half on dark, so a line always shows on the plot
    const int lo = Theme::isDark() ? 96 : 0;
    auto channel = [lo] { return lo + QRandomGenerator::global()->bounded(160); };
    const int r = channel(), g = channel(), b = channel();
    return QColor(r, g, b);
}
