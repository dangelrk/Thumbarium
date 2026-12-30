// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "jobswin.h"

#include "appsettings.h"
#include "drivebox.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

static const int MostParallel = 4;

int JobsWin::parallel()
{
	return qBound(1, AppSettings().value("parallelMedia", 3).toInt(), MostParallel);
}

JobsWin::JobsWin(ScanQueue *queue, QWidget *parent) : QDialog(parent), mQueue(queue)
{
	setWindowTitle(tr("Jobs"));

	mList = new QTreeWidget;
	mList->setObjectName("orders");
	mList->setRootIsDecorated(false);
	mList->setUniformRowHeights(true);
	mList->setAlternatingRowColors(true);
	mList->setHeaderLabels({tr("Medium"), tr("State"), tr("Progress"), tr("Threads"), tr("Current file")});
	mList->header()->setStretchLastSection(false);
	mList->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	for(int column : {1, 4}) mList->header()->setSectionResizeMode(column, QHeaderView::Stretch);
	mList->setTextElideMode(Qt::ElideMiddle);		// the end of a path is its name

	const auto button = [this](const QString &text, const char *name, auto slot) {
		QPushButton *result = new QPushButton(text);
		result->setObjectName(name);
		result->setAutoDefault(false);
		connect(result, &QPushButton::clicked, this, slot);
		return result;
	};
	mPause	  = button(tr("Pause"), "pause", [this] { emit pauseRequested(current()); });
	mContinue = button(tr("Continue"), "continue", [this] { emit continueRequested(current()); });
	mRemove	  = button(tr("Remove"), "remove", [this] { mQueue->remove(current()); });
	mUp		  = button(tr("Up"), "up", [this] { mQueue->move(current(), -1); });
	mDown	  = button(tr("Down"), "down", [this] { mQueue->move(current(), 1); });
	mPauseAll = button(tr("Pause all"), "pauseAll", [this] { emit pauseRequested(0); });
	mContinueAll = button(tr("Continue all"), "continueAll", [this] { emit continueRequested(0); });
	mClear	  = button(tr("Remove finished"), "clear", [this] { mQueue->removeFinished(); });
	mUnreadable = button(tr("Unreadable files ..."), "unreadable", [this] { emit unreadableRequested(current()); });
	mUnreadable->setToolTip(tr("Which files of this medium could not be read, and why"));
	mRemove->setToolTip(tr("Only from this list. What has been read stays in the catalog."));

	mThreads = new QSpinBox;
	mThreads->setObjectName("threads");
	mThreads->setRange(0, ScanJob::mostThreads());
	mThreads->setSpecialValueText(tr("Automatic"));
	mThreads->setMinimumWidth(mThreads->fontMetrics().horizontalAdvance(tr("Automatic")) + 48);
	mThreads->setToolTip(tr("How many files of this medium are worked on at once. By default it depends on the drive and the processor; more need more memory. A CD is always read by one, and on a hard disk only one reads while the others work on what it has read."));
	connect(mThreads, &QSpinBox::valueChanged, this, [this](int threads) { if(current() != 0) emit threadsChanged(current(), threads); });

	mDrive = DriveBox::create();
	mDrive->setToolTip(mDrive->toolTip() + "\n\n" + tr("If the medium is being read just now, another choice applies after \"Pause\" and \"Continue\"."));
	connect(mDrive, &QComboBox::currentIndexChanged, this, [this] { if(current() != 0) emit driveChanged(current(), DriveBox::kind(mDrive)); });

	mParallel = new QSpinBox;
	mParallel->setObjectName("parallel");
	mParallel->setRange(1, MostParallel);
	mParallel->setValue(parallel());
	mParallel->setToolTip(tr("So many media are read at the same time, if they are on different drives. Those on the same drive always wait for each other, and all network drives count as one."));
	connect(mParallel, &QSpinBox::valueChanged, this, [this](int media) {
		AppSettings().setValue("parallelMedia", media);
		emit parallelChanged();
	});

	QHBoxLayout *one = new QHBoxLayout;
	for(QPushButton *widget : {mPause, mContinue, mRemove, mUp, mDown, mUnreadable}) one->addWidget(widget);
	one->addStretch();
	one->addWidget(new QLabel(tr("Read from:")));
	one->addWidget(mDrive);
	one->addWidget(new QLabel(tr("Threads:")));
	one->addWidget(mThreads);

	QDialogButtonBox *all = new QDialogButtonBox(QDialogButtonBox::Close);
	for(QPushButton *widget : {mPauseAll, mContinueAll, mClear}) all->addButton(widget, QDialogButtonBox::ActionRole);
	connect(all, &QDialogButtonBox::rejected, this, &JobsWin::reject);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(mList, 1);
	mDetails = new QLabel;
	mDetails->setObjectName("details");
	mDetails->setTextFormat(Qt::PlainText);
	mDetails->setWordWrap(true);
	mDetails->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(mDetails);
	layout->addLayout(one);
	QHBoxLayout *last = new QHBoxLayout;
	last->addWidget(new QLabel(tr("At the same time:")));
	last->addWidget(mParallel);
	last->addWidget(all, 1);
	layout->addLayout(last);
	resize(980, 320);
	restoreGeometry(AppSettings().value("jobsGeometry").toByteArray());
	connect(this, &QDialog::finished, this, [this] { AppSettings().setValue("jobsGeometry", saveGeometry()); });

	connect(mList, &QTreeWidget::currentItemChanged, this, &JobsWin::updateButtons);
	connect(mQueue, &ScanQueue::changed, this, &JobsWin::fill);
	connect(mQueue, &ScanQueue::progressed, this, [this](quint64 number) {
		for(int i = 0; i < mList->topLevelItemCount(); i++) {
			const ScanOrder *order = mQueue->find(number);
			if((order != nullptr) && (mList->topLevelItem(i)->data(0, Qt::UserRole).toULongLong() == number)) showOrder(mList->topLevelItem(i), *order);
		}
		if(number == current()) showDetails();
	});
	fill();
}

quint64 JobsWin::current() const
{
	return (mList->currentItem() == nullptr) ? 0 : mList->currentItem()->data(0, Qt::UserRole).toULongLong();
}

void JobsWin::fill()
{
	const quint64 selected = current();

	{
		const QSignalBlocker block(mList);
		mList->clear();
		for(const ScanOrder &order : mQueue->orders()) {
			QTreeWidgetItem *item = new QTreeWidgetItem(mList);
			item->setData(0, Qt::UserRole, order.number);
			showOrder(item, order);
			if(order.number == selected) mList->setCurrentItem(item);
		}
		if((mList->currentItem() == nullptr) && (mList->topLevelItemCount() > 0)) mList->setCurrentItem(mList->topLevelItem(0));
	}
	updateButtons();
}

void JobsWin::showOrder(QTreeWidgetItem *item, const ScanOrder &order)
{
	QString state = order.text;

	if(order.state == ScanOrder::Waiting)	  state = order.missing ? tr("Waiting for the medium, please connect it") : tr("Waiting for its turn");
	else if(order.state == ScanOrder::Paused) state = tr("Paused");
	else if(state.isEmpty())				  state = (order.state == ScanOrder::Running) ? tr("Starting ...") : (order.state == ScanOrder::Done) ? tr("Done") : tr("Failed");

	const QString file = (order.state == ScanOrder::Running) ? order.item : QString();
	const QString one  = QString(state).replace(QRegularExpression("\\n+"), QString::fromUtf8(" \xe2\x80\x93 "));
	item->setText(0, order.title());
	item->setToolTip(0, "<span>" + order.path.toHtmlEscaped() + "</span>");
	item->setText(1, one);
	item->setToolTip(1, "<span>" + state.toHtmlEscaped().replace('\n', "<br>") + "</span>");
	item->setText(2, (order.state == ScanOrder::Done) ? "100 %" : (order.fraction >= 0.0) ? QString("%1 %").arg(static_cast<int>(order.fraction * 100)) : QString());
	item->setText(3, (order.threads > 0) ? QString::number(order.threads) : tr("Automatic"));
	item->setText(4, file);
	item->setToolTip(4, file.isEmpty() ? QString() : "<span>" + file.toHtmlEscaped() + "</span>");
	item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
}

void JobsWin::showDetails()
{
	const ScanOrder *order = mQueue->find(current());
	const QString	 text  = ((order != nullptr) && (order->state == ScanOrder::Running)) ? order->details : QString();

	mDetails->setText(text);
	mDetails->setVisible(!text.isEmpty());
}

void JobsWin::updateButtons()
{
	const ScanOrder *order	 = mQueue->find(current());
	const bool		 open	 = (order != nullptr) && order->isOpen();
	const bool		 running = open && (order->state == ScanOrder::Running);
	const int		 index	 = mList->indexOfTopLevelItem(mList->currentItem());

	showDetails();
	mPause->setEnabled(open && (order->state != ScanOrder::Paused));
	mContinue->setEnabled((order != nullptr) && ((order->state == ScanOrder::Paused) || (order->state == ScanOrder::Failed)));
	mRemove->setEnabled((order != nullptr) && !running);
	mUnreadable->setEnabled((order != nullptr) && (order->medium != 0));
	mUp->setEnabled(open && !running && (index > 0));
	mDown->setEnabled(open && !running && (index + 1 < mList->topLevelItemCount()));
	mPauseAll->setEnabled(mQueue->count(ScanOrder::Waiting) + mQueue->count(ScanOrder::Running) > 0);
	mContinueAll->setEnabled(mQueue->count(ScanOrder::Paused) > 0);
	mClear->setEnabled(mQueue->count(ScanOrder::Done) + mQueue->count(ScanOrder::Failed) > 0);

	const QSignalBlocker block(mThreads), blockDrive(mDrive);
	mDrive->setEnabled(open);
	DriveBox::setKind(mDrive, (order != nullptr) ? order->drive : Drive::Automatic);
	mThreads->setEnabled(open);
	mThreads->setValue((order != nullptr) ? order->threads : 0);
}
