#include "newgraphdialog.h"
#include "ui_newgraphdialog.h"
#include <QApplication>
#include <QColorDialog>
#include <QPushButton>
#include "theme.h"
#include <QRandomGenerator>
#include "utility.h"
#include "helpwindow.h"
#ifdef Q_OS_WASM
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>
#endif

NewGraphDialog::NewGraphDialog(DBCHandler *handler, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::NewGraphDialog)
{
    ui->setupUi(this);

    dbcHandler = handler;

    connect(ui->colorSwatch, SIGNAL(clicked(bool)), this, SLOT(colorSwatchClick()));
    connect(ui->fillSwatch, SIGNAL(clicked(bool)), this, SLOT(fillSwatchClick()));
    connect(ui->btnAddGraph, SIGNAL(clicked(bool)), this, SLOT(addButtonClicked()));

    // web-savvycan: a random line colour that shows on the plot: dark ones on light, light ones on dark
    setSwatchColor(ui->colorSwatch, GraphParams::randomLineColor());
    setSwatchColor(ui->fillSwatch, QColor(128,128,128,0)); //light gray, no opacity so it is disabled by default

    ui->coPointStyle->addItem("None");
    ui->coPointStyle->addItem("Dot");
    ui->coPointStyle->addItem("Cross");
    ui->coPointStyle->addItem("Plus");
    ui->coPointStyle->addItem("Circle");
    ui->coPointStyle->addItem("Disc");
    ui->coPointStyle->addItem("Square");
    ui->coPointStyle->addItem("Diamond");
    ui->coPointStyle->addItem("Star");
    ui->coPointStyle->addItem("Triangle");
    ui->coPointStyle->addItem("TriangleInverted");
    ui->coPointStyle->addItem("Cross Inside Square");
    ui->coPointStyle->addItem("Plus Inside Square");
    ui->coPointStyle->addItem("Cross Inside Circle");
    ui->coPointStyle->addItem("Plus Inside Circle");
    ui->coPointStyle->addItem("Peace Sign");

    connect(ui->cbNodes, SIGNAL(currentIndexChanged(int)), this, SLOT(loadMessages(int)));
    connect(ui->cbMessages, SIGNAL(currentIndexChanged(int)), this, SLOT(loadSignals(int)));
    connect(ui->gridData, SIGNAL(gridClicked(int)), this, SLOT(bitfieldClicked(int)));
    connect(ui->txtDataLen, SIGNAL(textChanged(QString)), this, SLOT(handleDataLenUpdate()));
    connect(ui->txtStartBit, SIGNAL(textChanged(QString)), this, SLOT(handleStartBitUpdate()));
    connect(ui->cbIntel, SIGNAL(toggled(bool)), this, SLOT(drawBitfield()));
    connect(ui->btnCopySignal, SIGNAL(clicked(bool)), this, SLOT(copySignalToParamsUI()));
    connect(ui->cbSignals, SIGNAL(currentIndexChanged(int)), this, SLOT(drawBitfield()));
    // web-savvycan: the bit grid follows the frame's length (CAN FD: up to 64 bytes)
    connect(ui->txtID, SIGNAL(textChanged(QString)), this, SLOT(handleIdUpdate()));
    connect(ui->editFrameLen, SIGNAL(textChanged(QString)), this, SLOT(drawBitfield()));

    startBit = 0;
    dataLen = 1;
    assocSignal = nullptr;

    loadNodes();

    installEventFilter(this);
#ifdef Q_OS_WASM
    compactLayout();
#endif
}

#ifdef Q_OS_WASM
// web-savvycan (usability study M5; owner 2026-11-01 on a MacBook: "the graph settings on my mac is too long"): the
// same fields, laid out to fit a page down to ~600 px high: the bit grid on the left at a size that fits, beside it
// the DBC signal picker and the bit fields in two columns, the line style in one row below, and the buttons pinned
// at the bottom outside a scroll area (the rest scrolls when the page is smaller still). "Add this graph" is the
// default button (Enter adds the graph); Cancel closes without one. The desktop keeps SavvyCAN's layout.
void NewGraphDialog::compactLayout()
{
    delete layout();   // the .ui's layouts (the widgets stay, children of the dialog)
    ui->line->hide();
    ui->line_2->hide();

    auto *content = new QWidget;
    auto *grid = new QGridLayout(content);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);

    // Name and ID across the top
    auto *top = new QGridLayout;
    top->addWidget(ui->label_12, 0, 0);
    top->addWidget(ui->txtName, 0, 1);
    top->addWidget(ui->label, 0, 2);
    top->addWidget(ui->txtID, 0, 3);
    top->setColumnStretch(1, 3);
    top->setColumnStretch(3, 2);
    grid->addLayout(top, 0, 0, 1, 2);

    // left: the bit grid (click a bit: the start bit)
    auto *left = new QVBoxLayout;
    left->addWidget(ui->label_2);
    left->addWidget(ui->gridData, 1);
    left->addStretch(0);
    grid->addLayout(left, 1, 0, 2, 1);

    // right, top: Graph a DBC Signal
    auto *dbc = new QGridLayout;
    ui->label_11->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    dbc->addWidget(ui->label_11, 0, 0, 1, 2);
    for (QLabel *l : {ui->label_19, ui->label_9, ui->label_10}) l->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    dbc->addWidget(ui->label_19, 1, 0);
    dbc->addWidget(ui->cbNodes, 1, 1);
    dbc->addWidget(ui->label_9, 2, 0);
    dbc->addWidget(ui->cbMessages, 2, 1);
    dbc->addWidget(ui->label_10, 3, 0);
    dbc->addWidget(ui->cbSignals, 3, 1);
    auto *copyRow = new QHBoxLayout;
    copyRow->addWidget(ui->btnCopySignal);
    copyRow->addWidget(ui->lblMsgStatus, 1);
    dbc->addLayout(copyRow, 4, 0, 1, 2);
    dbc->setColumnStretch(1, 1);
    grid->addLayout(dbc, 1, 1);

    // right, below: the bits, two columns of label + field
    auto *bits = new QGridLayout;
    bits->setHorizontalSpacing(8);
    const QList<QPair<QWidget *, QWidget *>> fields = {
        {ui->label_startbit, ui->txtStartBit}, {ui->label_14, ui->txtDataLen},
        {ui->label_13, ui->cbIntel},          {ui->label_3, ui->cbSigned},
        {ui->label_4, ui->txtMask},           {ui->label_5, ui->txtBias},
        {ui->label_6, ui->txtScale},          {ui->label_7, ui->txtStride},
        {ui->label_18, ui->editBus},          {ui->label_framelen, ui->editFrameLen}};
    for (int i = 0; i < fields.size(); i++) {
        bits->addWidget(fields[i].first, i / 2, (i % 2) * 2);
        bits->addWidget(fields[i].second, i / 2, (i % 2) * 2 + 1);
    }
    bits->setColumnStretch(1, 1);
    bits->setColumnStretch(3, 1);
    grid->addLayout(bits, 2, 1);
    grid->setRowStretch(3, 1);

    // the line's style in one row
    auto *style = new QHBoxLayout;
    style->setSpacing(6);
    for (QWidget *w : {static_cast<QWidget *>(ui->label_16), static_cast<QWidget *>(ui->cbOnlyPoints),
                       static_cast<QWidget *>(ui->label_17), static_cast<QWidget *>(ui->coPointStyle),
                       static_cast<QWidget *>(ui->label_15), static_cast<QWidget *>(ui->spinLineWidth),
                       static_cast<QWidget *>(ui->label_8), static_cast<QWidget *>(ui->colorSwatch),
                       static_cast<QWidget *>(ui->label55), static_cast<QWidget *>(ui->fillSwatch)})
        style->addWidget(w);
    style->addStretch(1);
    grid->addLayout(style, 4, 0, 1, 2);
    grid->setColumnStretch(1, 1);

    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("graphSettingsScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(content);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // pinned at the bottom
    auto *cancel = new QPushButton(tr("Cancel"));
    cancel->setAutoDefault(false);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(ui->btnAddGraph);
    for (QPushButton *b : findChildren<QPushButton *>()) b->setAutoDefault(false);
    ui->btnAddGraph->setAutoDefault(true);
    ui->btnAddGraph->setDefault(true);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(10, 8, 10, 8);
    outer->addWidget(scroll, 1);
    outer->addLayout(buttons);
    scrollArea = scroll;
    fitGridToPage();
}

// The bit grid's cells as large as the page allows: 24 px at most, 14 at least (the grid's text is sized by them).
void NewGraphDialog::fitGridToPage()
{
    const int bytes = ui->gridData->getBytesToDraw() > 0 ? ui->gridData->getBytesToDraw() : 8;
    const int cols = bytes > 32 ? 32 : bytes > 8 ? 16 : 8;
    const int rows = bytes > 16 ? 16 : 8;
    const QWidget *top = window()->parentWidget() ? window()->parentWidget()->window() : nullptr;
    const int pageH = top ? top->height() : 800;
    // the rest of the dialog (top row, style row, buttons, title bar, margins) takes ~190 px
    const int pageW = top ? top->width() : 1280;
    // by height, and by width: the fields beside the grid keep ~520 px (a 64-byte grid has 32 columns)
    const int cell = qBound(14, qMin((pageH - 190 - 30) / rows, (pageW - 520) / cols), 24);
    ui->gridData->setMinimumSize(cols * cell + 20, rows * cell + 20);
    ui->gridData->setMaximumHeight(rows * cell + 40);
    // never larger than the page (a dialog wider than the page moved the whole page aside, its buttons out of reach)
    setMaximumSize(qMax(300, pageW - 8), qMax(300, pageH - 8));
    // the scroll area as large as its content up to the page (QScrollArea's own size hint stops at ~600 x 400)
    if (scrollArea && scrollArea->widget()) {
        scrollArea->widget()->adjustSize();
        const QSize want = scrollArea->widget()->sizeHint();
        scrollArea->setMinimumSize(qMin(want.width() + 4, pageW - 40), qMin(want.height() + 4, pageH - 130));
    }
    if (isVisible()) {   // grown or shrunk while open (a longer frame's grid): its size and place again, on the page
        adjustSize();
        if (top) {
            const QRect f = frameGeometry();
            const QPoint at(top->x() + qBound(0, f.x() - top->x(), qMax(0, top->width() - f.width())),
                            top->y() + qBound(0, f.y() - top->y(), qMax(0, top->height() - f.height())));
            if (at != f.topLeft()) move(pos() + (at - f.topLeft()));
        }
    }
}
#endif

NewGraphDialog::~NewGraphDialog()
{
    removeEventFilter(this);
    delete ui;
}

void NewGraphDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    if(shownFromPlotEdit == false)
        loadNodes();
    drawBitfield();
#ifdef Q_OS_WASM
    fitGridToPage();
    adjustSize();   // as small as its content: the page's cap (windowtabs) and the scroll area do the rest
    ui->txtName->setFocus(Qt::OtherFocusReason);   // typing goes to Name (not to a button: Space would press it)
    // centred on the page again (Qt placed it for its size before adjustSize() made it smaller)
    if (const QWidget *top = parentWidget() ? parentWidget()->window() : nullptr) {
        const QRect f = frameGeometry();
        const QPoint at(top->x() + (top->width() - f.width()) / 2, top->y() + qMax(0, (top->height() - f.height()) / 2));
        move(pos() + (at - f.topLeft()));
    }
#endif
    qDebug() << "S" << ui->gridData->geometry();
}

bool NewGraphDialog::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::KeyRelease) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        switch (keyEvent->key())
        {
        case Qt::Key_F1:
            HelpWindow::getRef()->showHelp("graphsetup.md");
            break;
        }
        return true;
    } else {
        // standard event processing
        return QObject::eventFilter(obj, event);
    }
    return false;
}

void NewGraphDialog::addButtonClicked()
{
    accept();
}

// web-savvycan: a colour swatch shows its colour, with its "CHANGE" in black or white, whichever reads on it (a light
// line colour in the dark theme had light text on it); a transparent swatch keeps the theme's text colour (a palette
// with only the roles set here: the others follow the theme, also when it is switched).
void NewGraphDialog::setSwatchColor(QPushButton *swatch, const QColor &color)
{
    QPalette p;
    p.setColor(QPalette::Button, color);
    if (color.alpha() >= 128) p.setColor(QPalette::ButtonText, color.lightness() >= 128 ? QColor(Qt::black) : QColor(Qt::white));
    swatch->setPalette(p);
}

void NewGraphDialog::colorSwatchClick()
{
    QColor newColor = QColorDialog::getColor(ui->colorSwatch->palette().button().color());
    if (!newColor.isValid()) return; // cancelled
    setSwatchColor(ui->colorSwatch, newColor);
}

void NewGraphDialog::fillSwatchClick()
{
    QColor newColor = QColorDialog::getColor(ui->fillSwatch->palette().button().color(), nullptr, "Pick A Color", QColorDialog::ShowAlphaChannel);
    if (!newColor.isValid()) return; // cancelled
    setSwatchColor(ui->fillSwatch, newColor);
}

//check whether the current values on the left match the signal selected on the right
void NewGraphDialog::checkSignalAgreement()
{
    GraphParams testingParams;
    bool bAgree = true;
    bool sigSigned = false;
    DBC_SIGNAL *sig = nullptr;
    DBC_MESSAGE *msg = nullptr;

    if (dbcHandler == nullptr) return;
    if (dbcHandler->getFileCount() == 0) return;    

    QString fullyQualifiedNodeName = ui->cbNodes->itemText(ui->cbNodes->currentIndex());
    QString msgName = ui->cbMessages->currentText();
    msg = dbcHandler->findMessage(msgName, fullyQualifiedNodeName);
    if (msg)
    {
        sig = msg->sigHandler->findSignalByName(ui->cbSignals->currentText());
    }
    else
    {
        ui->lblMsgStatus->setText("Msg ID doesn't exist in DBC");
        return;
    }

    if (sig)
    {
        if (sig->valType == SIGNED_INT) sigSigned = true;

        testingParams.ID = Utility::ParseStringToNum(ui->txtID->text());
        testingParams.bias = ui->txtBias->text().toFloat();
        testingParams.isSigned = ui->cbSigned->isChecked();
        testingParams.intelFormat = ui->cbIntel->isChecked();
        testingParams.scale = ui->txtScale->text().toFloat();
        testingParams.startBit = startBit;
        testingParams.numBits = dataLen;

        if (testingParams.ID != msg->ID)
            bAgree = false;
        if (fabs(testingParams.bias - sig->bias) > 0.01)
            bAgree = false;
        if (testingParams.isSigned != sigSigned)
            bAgree = false;
        if (testingParams.intelFormat != sig->intelByteOrder)
            bAgree = false;
        if (fabs(testingParams.scale - sig->factor) > 0.01)
            bAgree = false;
        if (testingParams.startBit != sig->startBit)
            bAgree = false;
        if (testingParams.numBits != sig->signalSize)
            bAgree = false;
    }
    else
    {
        ui->lblMsgStatus->setText("Signal name doesn't exist in DBC");
        return;
    }

    if (bAgree)
    {
        ui->lblMsgStatus->setText("Graph params match this signal");
        //assocSignal = sig;
    }
    else
    {
        ui->lblMsgStatus->setText("Signal and Graph Params do not match");
        //assocSignal = nullptr; //ya done broke it, null the associated signal since the user is changing things
    }
}

void NewGraphDialog::clearParams()
{
    ui->txtID->clear();
    ui->txtBias->clear();
    ui->txtMask->clear();
    ui->txtScale->clear();
    ui->txtStride->clear();
    ui->txtName->clear();
}

void NewGraphDialog::setParams(GraphParams &params)
{
    shownFromPlotEdit = true;

    ui->txtBias->setText(QString::number(params.bias));
    ui->txtMask->setText(Utility::formatNumber(params.mask));
    ui->txtScale->setText(QString::number(params.scale));
    ui->txtStride->setText(QString::number(params.stride));
    ui->cbSigned->setChecked(params.isSigned);
    ui->cbIntel->setChecked(params.intelFormat);

    startBit = params.startBit;
    ui->txtStartBit->blockSignals(true);
    ui->txtStartBit->setText(QString::number(startBit));
    ui->txtStartBit->blockSignals(false);
    dataLen = params.numBits;
    ui->txtDataLen->setText(QString::number(dataLen));
    ui->txtID->setText(Utility::formatCANID(params.ID));
    ui->txtName->setText(params.graphName);
    ui->editBus->setText(QString::number(params.bus));
    ui->editFrameLen->setText(QString::number(params.frameLen));
    setSwatchColor(ui->colorSwatch, params.lineColor);
    setSwatchColor(ui->fillSwatch, params.fillColor);
    ui->cbOnlyPoints->setChecked(params.drawOnlyPoints);
    ui->spinLineWidth->setValue(params.lineWidth);
    ui->coPointStyle->setCurrentIndex(params.pointType);

    assocSignal = params.associatedSignal;

    loadNodes();

    if (assocSignal)
    {
        auto msg = assocSignal->parentMessage;
        auto node = msg->sender;

        bool nodeFound = false;
        for(int i=0; i<ui->cbNodes->count(); i++)
        {
            if(ui->cbNodes->itemText(i) == node->sourceFileName + Utility::fullyQualifiedNameSeperator + node->name)
            {
                ui->cbNodes->setCurrentIndex(i);
                nodeFound = true;
                break;
            }
        }

        qDebug() << "Matching plot params to Node: " << nodeFound;

        if(nodeFound)
        {
            bool msgFound = false;
            for(int i=0; i<ui->cbMessages->count(); i++)
            {
                if(ui->cbMessages->itemText(i) == msg->name)
                {
                    ui->cbMessages->setCurrentIndex(i);
                    msgFound = true;
                    break;
                }
            }

            qDebug() << "Matching plot params to Msg: " << msgFound;

            if(msgFound)
            {
                bool sigFound = false;
                for(int i=0; i<ui->cbSignals->count(); i++)
                {
                    if(ui->cbSignals->itemText(i) == assocSignal->name)
                    {
                        ui->cbSignals->setCurrentIndex(i);
                        sigFound = true;
                        break;
                    }
                }

                qDebug() << "Matching plot params to Signal: " << sigFound;
            }
        }
    }
    //ui->cbNodes->model()->


    //loadSignals(0);
    drawBitfield();
    checkSignalAgreement();
}

void NewGraphDialog::getParams(GraphParams &params)
{
    params.lineColor = ui->colorSwatch->palette().button().color();
    params.fillColor = ui->fillSwatch->palette().button().color();
    params.graphName = ui->txtName->text();

    params.lineWidth = ui->spinLineWidth->value();
    params.drawOnlyPoints = ui->cbOnlyPoints->isChecked();
    params.pointType = ui->coPointStyle->currentIndex();

    params.ID = Utility::ParseStringToNum(ui->txtID->text());
    params.bias = ui->txtBias->text().toFloat();
    params.isSigned = ui->cbSigned->isChecked();
    params.intelFormat = ui->cbIntel->isChecked();
    params.mask = Utility::ParseStringToNum(ui->txtMask->text());
    params.scale = ui->txtScale->text().toFloat();
    params.stride = Utility::ParseStringToNum(ui->txtStride->text());
    params.bus = Utility::ParseStringToNum(ui->editBus->text());
    params.frameLen = ui->editFrameLen->text().toInt();

    params.startBit = startBit;
    params.numBits = dataLen;

    params.associatedSignal = assocSignal;

    //now catch stupidity and bring it to defaults
    if (params.mask == 0) params.mask = 0xFFFFFFFF;
    if (fabs(params.scale) < 0.00000001) params.scale = 1.0f;
    if (params.stride < 1) params.stride = 1;
}

void NewGraphDialog::loadNodes()
{
    int numFiles;
    ui->cbNodes->clear();
    if (dbcHandler == nullptr) return;
    if ((numFiles = dbcHandler->getFileCount()) == 0) return;
    qDebug() << numFiles;
    for (int f = 0; f < numFiles; f++)
    {
        DBCFile* thisFile = dbcHandler->getFileByIdx(f);
        qDebug() << thisFile->messageHandler->getCount();

        QList<QString> names;
        QList<DBC_MESSAGE*> msgs = thisFile->messageHandler->getMsgsAsList();

        for (int x = 0; x < thisFile->dbc_nodes.count(); x++)
        {
            bool messagesInNode = false;
            for (int m = 0; m < thisFile->messageHandler->getCount(); m++)
            {
                if(msgs[m]->sender->name == thisFile->dbc_nodes[x]->name)
                {
                    messagesInNode = true;
                    break;
                }
            }
            if(messagesInNode)
            {
                QString fullyQualifiedNodeName = thisFile->getFilenameNoExt() + Utility::fullyQualifiedNameSeperator + thisFile->dbc_nodes[x]->name;
                names.append(fullyQualifiedNodeName);
            }
        }

        if(names.count() > 0)
        {
            names.sort();
            ui->cbNodes->addItem("----" + thisFile->getFilename());
            Utility::SetComboBoxItemEnabled(ui->cbNodes, ui->cbNodes->count() -1, false);
            for(int i=0; i<names.count(); i++)
                ui->cbNodes->addItem(names[i]);
        }
    }
}

void NewGraphDialog::loadMessages(int idx)
{
    int numFiles = 0;
    ui->cbMessages->clear();
    if (dbcHandler == nullptr) return;
    if ((numFiles = dbcHandler->getFileCount()) == 0) return;
    qDebug() << numFiles;

    QString displayedNodeName = ui->cbNodes->itemText(idx);

    for (int f = 0; f < numFiles; f++)
    {
        qDebug() << dbcHandler->getFileByIdx(f)->messageHandler->getCount();

        QList<DBC_MESSAGE*> msgs = dbcHandler->getFileByIdx(f)->messageHandler->getMsgsAsList();

        for (int x = 0; x < msgs.count(); x++)
        {
            QString fullyQualifiedNodeName = dbcHandler->getFileByIdx(f)->getFilenameNoExt() + Utility::fullyQualifiedNameSeperator + msgs[x]->sender->name;
            if(fullyQualifiedNodeName == displayedNodeName)
                ui->cbMessages->addItem(msgs[x]->name);
        }
    }
}

void NewGraphDialog::loadSignals(int idx)
{
    Q_UNUSED(idx);

    ui->cbSignals->clear();

    //search through all DBC files in order to try to find a message with the given name
    QString fullyQualifiedNodeName = ui->cbNodes->itemText(ui->cbNodes->currentIndex());
    DBC_MESSAGE *msg = dbcHandler->findMessage(ui->cbMessages->currentText(), fullyQualifiedNodeName);
    if (msg == nullptr) return;

    DBC_SIGNAL *sig;
    QList<DBC_SIGNAL *> sigs = msg->sigHandler->getSignalsAsList();

    for (int x = 0; x < msg->sigHandler->getCount(); x++)
    {
        sig = sigs[x];
        if (sig)
        {
            ui->cbSignals->addItem(sig->name);
            if (assocSignal && sig->name == assocSignal->name)
            {
                ui->cbSignals->setCurrentIndex(ui->cbSignals->count() - 1);
                //qDebug() << "Found me";
            }
        }
    }
    ui->cbSignals->model()->sort(0);
    checkSignalAgreement();
}

void NewGraphDialog::bitfieldClicked(int bit)
{
    qDebug() << "Clicked bit: " << bit;
    startBit = bit;
    ui->txtStartBit->blockSignals(true);
    ui->txtStartBit->setText(QString::number(startBit));
    ui->txtStartBit->blockSignals(false);
    drawBitfield();    
}

void NewGraphDialog::handleStartBitUpdate()
{
    startBit = ui->txtStartBit->text().toInt();
    if (startBit < 0) startBit = 0;
    if (startBit > 511) startBit = 511;
    drawBitfield();
}

void NewGraphDialog::drawBitfield()
{
    qDebug() << "Draw Bitfield";
    uint8_t bitField[64];  // 512 bits: a CAN FD frame
    uint8_t refField[64];  // the start bit only, so the grid sets it apart
    int endBit, sBit;

    memset(bitField, 0, 64);
    memset(refField, 0, 64);
    startBit = qBound(0, startBit, 511); // web-savvycan: a loaded definition can say anything

    //make the start bit a different color to set it apart
    refField[Utility::getByteFromBitPosition(startBit)] |= 1 << Utility::getBitFromBitPosition(startBit);
    bitField[Utility::getByteFromBitPosition(startBit)] |= 1 << Utility::getBitFromBitPosition(startBit);

    if (ui->cbIntel->isChecked())
    {
        endBit = startBit + dataLen - 1;
        if (startBit < 0) startBit = 0;
        if (endBit > 511) endBit = 511;
        for (int y = startBit; y <= endBit; y++)
        {
            //bitField |= 1ull << y;
            bitField[Utility::getByteFromBitPosition(y)] |= 1 << Utility::getBitFromBitPosition(y);
        }
    }
    else //big endian / motorola format
    {
        //much more irritating than the intel version...
        int size = dataLen;
        sBit = startBit;
        while (size > 0)
        {
            //bitField |= 1ull << sBit;
            bitField[Utility::getByteFromBitPosition(sBit)] |= 1 << Utility::getBitFromBitPosition(sBit);
            size--;
            if ((sBit % 8) == 0) sBit += 15;
            else sBit--;
            if (sBit > 511) sBit = 511;
        }
    }

    int highestByte = 0;
    for (int b = 0; b < 64; b++) if (bitField[b]) highestByte = b;
    fitGrid(highestByte);

    ui->gridData->setReference((unsigned char *)&refField, false);
    ui->gridData->updateData((unsigned char *)&bitField, true);

    checkSignalAgreement();
}

// web-savvycan: the bit grid covers the frame: the newest frame of this ID in the trace, the Frame Length field, the
// DBC message and the bits picked, whichever is longest; 8 bytes at least (SavvyCAN's grid), up to CAN FD's 64.
void NewGraphDialog::fitGrid(int highestByte)
{
    int bytes = qMax(8, qMax(frameLenHint, highestByte + 1));
    bytes = qMax(bytes, qMin(64, ui->editFrameLen->text().toInt()));
    bytes = bytes <= 8 ? 8 : bytes <= 16 ? 16 : bytes <= 32 ? 32 : 64; // the grid's layouts (CANDataGrid)
    if (ui->gridData->getBytesToDraw() == bytes) return;
    ui->gridData->setBytesToDraw(bytes);
#ifdef Q_OS_WASM
    fitGridToPage();
#else
    const int cols = bytes > 32 ? 32 : bytes > 8 ? 16 : 8;
    ui->gridData->setMinimumSize(qMax(280, cols * 20 + 24), 280); // wider, not taller: the dialog is as tall as the page
#endif
}

// The frame length of the ID typed in: its newest frame among the last 100 000 in the trace, or its DBC message.
void NewGraphDialog::handleIdUpdate()
{
    frameLenHint = 0;
    const QString text = ui->txtID->text().trimmed();
    if (!text.isEmpty())
    {
        const uint32_t id = uint32_t(Utility::ParseStringToNum(text));
        if (dbcHandler)
            if (DBC_MESSAGE *msg = dbcHandler->findMessage(id)) frameLenHint = int(qMin(64u, msg->len));
        const qsizetype count = modelFrames ? modelFrames->count() : 0;
        for (qsizetype i = count - 1; i >= 0 && i >= count - 100000; i--)
        {
            const CommFrame frame = modelFrames->at(i);
            if (frame.frameId() == id && frame.isDataFrame())
            {
                frameLenHint = qMax(frameLenHint, int(frame.payload().length()));
                break;
            }
        }
    }
    drawBitfield();
}

void NewGraphDialog::handleDataLenUpdate()
{
    dataLen = ui->txtDataLen->text().toInt();
    if (dataLen < 1) dataLen = 1;
    if (dataLen > 64) dataLen = 64;
    drawBitfield();
    checkSignalAgreement();
}

void NewGraphDialog::copySignalToParamsUI()
{
    assocSignal = nullptr;
    DBC_MESSAGE *msg = nullptr;

    QString fullyQualifiedNodeName = ui->cbNodes->itemText(ui->cbNodes->currentIndex());
    QString msgName = ui->cbMessages->itemText(ui->cbMessages->currentIndex());

    msg = dbcHandler->findMessage(msgName, fullyQualifiedNodeName);

    if (!msg) return;
    DBC_SIGNAL *sig = msg->sigHandler->findSignalByName(ui->cbSignals->currentText());
    if (!sig) return;

    startBit = sig->startBit;
    ui->txtStartBit->blockSignals(true);
    ui->txtStartBit->setText(QString::number(startBit));
    ui->txtStartBit->blockSignals(false);
    ui->txtBias->setText(QString::number(sig->bias));
    ui->txtDataLen->setText(QString::number(sig->signalSize));
    ui->txtID->setText(Utility::formatCANID(msg->ID));
    ui->txtMask->setText("0xFFFFFFFF");
    ui->txtName->setText(sig->name);
    ui->txtScale->setText(QString::number(sig->factor));
    ui->txtStride->setText("1");
    ui->cbIntel->setChecked(sig->intelByteOrder);
    if (sig->valType == SIGNED_INT) ui->cbSigned->setChecked(true);
        else ui->cbSigned->setChecked(false);
    drawBitfield();
    assocSignal = sig;
    checkSignalAgreement();
}
