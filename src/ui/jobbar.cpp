// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "jobbar.h"

#include "icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QToolButton>

#include <algorithm>

JobBar::JobBar(QWidget *parent) : QWidget(parent)
{
	mText	= new QLabel;
	mBar	= new QProgressBar;
	mButton = new QToolButton;
	mList	= new QToolButton;
	mList->setObjectName("jobs");
	mList->setText(tr("Jobs ..."));
	mList->hide();
	connect(mList, &QToolButton::clicked, this, &JobBar::listRequested);
	mText->setTextFormat(Qt::PlainText);
	mBar->setFixedWidth(140);
	mBar->setTextVisible(true);
	mButton->setAutoRaise(false);
	mButton->setObjectName("job");

	QHBoxLayout *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(mText);
	layout->addWidget(mBar);
	layout->addWidget(mButton);
	layout->addWidget(mList);

	connect(mButton, &QToolButton::clicked, this, [this] {
		if(mLines.isEmpty()) {
			emit continueRequested();
			return;
		}
		if(mLines.constFirst().canPause) emit pauseRequested();
		cancelJob();
	});
	hide();
}

// a name in it must not become HTML
static QString tipOf(const QString &text)
{
	return text.isEmpty() ? QString() : "<span>" + text.toHtmlEscaped().replace('\n', "<br>") + "</span>";
}

void JobBar::setText(const QString &text, const QString &tip)
{
	mText->setText(text);
	for(QWidget *widget : {static_cast<QWidget *>(mText), static_cast<QWidget *>(mBar)}) widget->setToolTip(tipOf(tip));
}

JobBar::Line *JobBar::lineOf(const Job *job)
{
	for(Line &line : mLines) if(line.job == job) return &line;
	return nullptr;
}

// One job in detail, of several only how far they are together
void JobBar::update()
{
	if(mLines.isEmpty()) return;

	const Line &first	  = mLines.constFirst();
	QString		text	  = first.name.isEmpty() ? first.text : first.name + ": " + first.text;
	QString		tip		  = first.tip;
	double		fraction  = 0.0;
	bool		known	  = true;
	bool		cancelled = true;
	QStringList lines;
	for(const Line &line : std::as_const(mLines)) {
		known	  = known && (line.fraction >= 0.0);
		cancelled = cancelled && line.job->isCancelled();
		fraction += line.fraction / mLines.size();
		lines << line.name + ": " + line.text;
	}
	if(mLines.size() > 1) {
		text = cancelled ? first.text : tr("%n media are being read", nullptr, static_cast<int>(mLines.size()));
		tip	 = lines.join('\n');
	}
	if(mWaiting > 0) text += " (" + tr("%n waiting", nullptr, mWaiting) + ")";

	setText(text, tip);
	mBar->setRange(0, known ? 1000 : 0);		// moving until the total is known
	if(known) mBar->setValue(static_cast<int>(fraction * 1000));
	mBar->show();
	mButton->setText(first.canPause ? tr("Pause") : tr("Cancel"));
	mButton->setToolTip(first.canPause ? tr("What has been read is kept") : QString());
	mButton->setEnabled(!cancelled);
	mButton->show();
	updateList();
	show();
}

// Media are in the list of jobs, also a single one: there it says which file is being read
void JobBar::updateList()
{
	mList->setVisible((mWaiting > 0) || std::any_of(mLines.cbegin(), mLines.cend(), [](const Line &line) { return line.canPause; }));
}

void JobBar::setWaiting(int jobs)
{
	mWaiting = jobs;
	updateList();
	update();
}

void JobBar::start(Job *job, bool canPause, const QString &name)
{
	Line line;

	line.job	  = job;
	line.canPause = canPause;
	line.name	  = name;
	line.text	  = job->title();
	mLines << line;
	connect(job, &Job::progress, this, [this, job](const JobProgress &state) { showProgress(job, state); });
	update();
}

void JobBar::rename(const Job *job, const QString &name)
{
	Line *line = lineOf(job);

	if(line == nullptr) return;
	line->name = name;
	update();
}

void JobBar::finish(Job *job)
{
	disconnect(job, nullptr, this, nullptr);
	mLines.removeIf([job](const Line &line) { return line.job == job; });
	if(mLines.isEmpty()) hide();
	else				 update();
}

void JobBar::finish()
{
	while(!mLines.isEmpty()) finish(mLines.constFirst().job);
	hide();
}

void JobBar::offer(const QString &text, const QString &tip, bool canContinue)
{
	if(!mLines.isEmpty()) return;

	setText(text, tip);
	mBar->hide();
	mList->setVisible(mWaiting > 0);
	mButton->setText(tr("Continue"));
	mButton->setToolTip(tipOf(tip));
	mButton->setEnabled(true);
	mButton->setVisible(canContinue);
	setVisible(!text.isEmpty());
}

void JobBar::cancelJob(Job *job)
{
	for(Line &line : mLines) {
		if((job != nullptr) && (line.job != job)) continue;
		line.job->cancel();
		line.text	  = tr("Stopping, waiting for the drive ...");
		line.tip.clear();
		line.fraction = -1.0;
		emit described(line.job, line.text, QString(), QString(), line.fraction);
	}
	update();
}

QString JobBar::formatTime(qint64 seconds)
{
	if(seconds < 60)   return tr("less than a minute");
	if(seconds < 3600) return tr("about %n minute(s)", nullptr, static_cast<int>((seconds + 30) / 60));
	if(seconds >= 48 * 3600) return tr("about %n day(s)", nullptr, static_cast<int>((seconds + 43200) / 86400));

	return tr("about %1 h %2 min").arg(seconds / 3600).arg((seconds % 3600) / 60);
}

// How much is done of what, and how fast
static QString detailsOf(const JobProgress &state)
{
	const QLocale locale;
	QStringList	  lines, speed, parts;

	if(!state.estimates || (state.totalBytes <= 0)) return QString();

	const auto size = [&locale](double bytes) { return locale.formattedDataSize(static_cast<qint64>(bytes), 1); };
	speed << JobBar::tr("%1 of %2 processed").arg(size(state.bytes), size(state.totalBytes));
	if(state.recentBytes > 0.0)	   speed << JobBar::tr("%1/s just now").arg(size(state.recentBytes));
	if(state.bytesPerSecond > 0.0) speed << JobBar::tr("%1/s on average").arg(size(state.bytesPerSecond));
	if(state.recentFiles > 0.0)	   speed << JobBar::tr("%1 files/s").arg(locale.toString(state.recentFiles, 'f', (state.recentFiles < 10.0) ? 1 : 0));
	lines << speed.join(QString::fromUtf8(" \xc2\xb7 "));
	for(const Pace::Part &part : state.parts) {
		const QString name = FileType::name(part.type);
		parts << (name.isEmpty() ? JobBar::tr("Other files") : name) + ' ' + JobBar::tr("%1 of %2").arg(locale.toString(part.done), locale.toString(part.total));
	}
	if(!parts.isEmpty()) lines << parts.join(QString::fromUtf8(" \xc2\xb7 "));
	return lines.join('\n');
}

void JobBar::showProgress(Job *job, const JobProgress &state)
{
	Line *line = lineOf(job);
	if((line == nullptr) || job->isCancelled()) return;

	const QLocale locale;
	QStringList	  parts = {state.step};
	double		  fraction = state.fraction;

	if(!line->typeShown.isValid() || (line->typeShown.elapsed() > 2000) || (state.type == FileType::GT_UNKNOWN)) {
		if(line->type != state.type) line->typeShown.start();
		line->type = state.type;
	}
	if(const QString name = FileType::name(line->type); !name.isEmpty()) parts.first() += " (" + name + ")";

	if(state.total >= 0)	  parts << tr("%1 of %2").arg(locale.toString(state.count), locale.toString(state.total));
	else if(state.count > 0) parts << (state.searching ? tr("%1 found").arg(locale.toString(state.count)) : locale.toString(state.count));
	if(state.errors > 0) parts << tr("%n unreadable", nullptr, state.errors);

	if(state.recentBytes > 0.0) parts << locale.formattedDataSize(static_cast<qint64>(state.recentBytes), 1) + "/s";

	if((fraction < 0.0) && (state.total > 0)) fraction = static_cast<double>(state.count) / state.total;
	if(state.estimates) {
		fraction = qMin(fraction, 1.0);
		line->timer.invalidate();
		if(state.remaining >= 0.0) parts << tr("%1 left").arg(formatTime(static_cast<qint64>(state.remaining)));
	} else if(fraction < 0.0) {
		line->timer.invalidate();
	} else {
		fraction = qMin(fraction, 1.0);
		if(!line->timer.isValid() || (fraction < line->firstFraction)) {
			line->timer.start();
			line->firstFraction = fraction;
		}
		// an estimate needs some data first
		const double  progress = fraction - line->firstFraction;
		const qint64 elapsed  = line->timer.elapsed();
		if((elapsed > 5000) && (progress > 0.0005)) parts << tr("%1 left").arg(formatTime(static_cast<qint64>(elapsed / 1000.0 / progress * (1.0 - fraction))));
	}

	const QString item	  = state.item.isEmpty() ? QString() : "\n" + state.item;
	const QString details = detailsOf(state);
	line->text	   = parts.join(", ");
	line->tip	   = job->title() + item + (details.isEmpty() ? QString() : "\n\n" + details);
	line->fraction = fraction;
	update();
	emit described(job, line->text, state.item, details, fraction);
}
