// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "scanqueue.h"

#include "appsettings.h"
#include "sealedtext.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

QString ScanOrder::title() const
{
	if(part.isEmpty())										return name;
	if(part.files.isEmpty() && (part.folders.size() == 1)) return name + " / " + part.folders.constFirst().name;
	return name + " (" + ScanQueue::tr("%n selected item(s)", nullptr, static_cast<int>(part.folders.size() + part.files.size())) + ")";
}

static QJsonArray toJson(const QList<EntryRef> &list)
{
	QJsonArray result;

	for(const EntryRef &one : list) result << QJsonArray{QString::number(one.id), QString::number(one.folder), one.name};
	return result;
}

static QList<EntryRef> refsFrom(const QJsonArray &list)
{
	QList<EntryRef> result;

	for(const QJsonValue &value : list) {
		const QJsonArray one = value.toArray();
		result << EntryRef{one.at(0).toString().toLongLong(), one.at(1).toString().toLongLong(), one.at(2).toString()};
	}
	return result;
}

static QJsonObject toJson(const ScanOrder &order)
{
	QJsonObject volume{{"path", order.volume.path}, {"label", order.volume.label}, {"fileSystem", order.volume.fileSystem}, {"size", QString::number(order.volume.size)},
					   {"subPath", order.volume.subPath}, {"mark", order.volume.mark}, {"markName", order.volume.markName}, {"network", order.volume.network}};
	QJsonArray	serials;
	for(const QString &serial : order.volume.serials) serials << serial;
	volume.insert("serials", serials);

	QJsonObject result{{"name", order.name}, {"path", order.path}, {"volume", volume}, {"medium", QString::number(order.medium)}, {"token", order.token}, {"type", static_cast<int>(order.type)},
					   {"anyVolume", order.anyVolume}, {"retryFailed", order.retryFailed}, {"retryDamaged", order.retryDamaged}, {"contentOnly", order.contentOnly}, {"threads", order.threads}, {"drive", static_cast<int>(order.drive)}};
	if(!order.part.folders.isEmpty()) result.insert("folders", toJson(order.part.folders));
	if(!order.part.files.isEmpty()) result.insert("files", toJson(order.part.files));
	if(order.part.all) result.insert("all", true);
	if(order.selection) result.insert("selection", order.selection->toText());
	return result;
}

static ScanOrder fromJson(const QJsonObject &object)
{
	const QJsonObject volume  = object.value("volume").toObject();
	const QJsonArray  serials = volume.value("serials").toArray();
	ScanOrder		  order;

	order.state	 = ScanOrder::Paused;
	order.name	 = object.value("name").toString();
	order.path	 = object.value("path").toString();
	order.medium = object.value("medium").toString().toLongLong();
	order.token	 = object.value("token").toString();
	order.type	 = static_cast<FolderRecord::Type>(object.value("type").toInt());
	order.anyVolume	  = object.value("anyVolume").toBool();
	order.retryFailed = object.value("retryFailed").toBool();
	order.retryDamaged = object.value("retryDamaged").toBool();
	order.contentOnly = object.value("contentOnly").toBool();
	order.part		  = {refsFrom(object.value("folders").toArray()), refsFrom(object.value("files").toArray()), object.value("all").toBool()};
	order.threads	  = qMax(0, object.value("threads").toInt());
	order.drive		  = Drive::kindFrom(object.value("drive").toInt());
	if(object.contains("selection")) order.selection = TypeSelection::fromText(object.value("selection").toString());

	order.volume.path		= volume.value("path").toString();
	order.volume.label		= volume.value("label").toString();
	order.volume.fileSystem = volume.value("fileSystem").toString();
	order.volume.size		= volume.value("size").toString().toLongLong();
	order.volume.subPath	= volume.value("subPath").toString();
	order.volume.mark		= volume.value("mark").toString();
	order.volume.markName	= volume.value("markName").toString();
	order.volume.network	= volume.value("network").toBool();
	for(int i = 0; i < MediumRecord::SystemCount; i++) order.volume.serials[i] = serials.at(i).toString();
	return order;
}

static QString keyOf(const QString &catalog)
{
	const QFileInfo file(catalog);
	const QString	path = file.canonicalFilePath().isEmpty() ? file.absoluteFilePath() : file.canonicalFilePath();

	return "orders/" + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
}

void ScanQueue::forget(const QString &catalog)
{
	AppSettings().remove(keyOf(catalog));
}

void ScanQueue::open(const QString &catalog, bool isNew)
{
	mOrders.clear();
	mKey.clear();
	if(!catalog.isEmpty()) {
		mKey = keyOf(catalog);
		if(isNew) {
			save();		// what is remembered was for the one before
		} else {
			const QJsonArray list = QJsonDocument::fromJson(SealedText::open(AppSettings().value(mKey).toString()).toUtf8()).array();
			for(const QJsonValue &value : list) {
				ScanOrder order = fromJson(value.toObject());
				if(order.name.isEmpty() || order.path.isEmpty() || ((order.medium != 0) && order.token.isEmpty())) continue;
				order.number = ++mLast;
				mOrders << order;
			}
		}
	}
	emit changed();
}

void ScanQueue::save()
{
	if(mKey.isEmpty()) return;

	QJsonArray list;
	// one that failed before it was in the catalog is known only here
	for(const ScanOrder &order : std::as_const(mOrders)) if(order.isOpen() || ((order.state == ScanOrder::Failed) && (order.medium == 0))) list << toJson(order);
	AppSettings settings;
	if(list.isEmpty()) settings.remove(mKey);
	else			   settings.setValue(mKey, SealedText::seal(QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact))));
}

int ScanQueue::indexOf(quint64 number) const
{
	for(int i = 0; i < mOrders.size(); i++) if(mOrders.at(i).number == number) return i;
	return -1;
}

const ScanOrder *ScanQueue::find(quint64 number) const
{
	const int index = indexOf(number);

	return (index < 0) ? nullptr : &mOrders.at(index);
}

const ScanOrder *ScanQueue::ofMedium(DataBase::Id medium) const
{
	for(const ScanOrder &order : mOrders) if(order.isOpen() && (order.medium == medium) && (medium != 0)) return &order;
	return nullptr;
}

int ScanQueue::count(ScanOrder::State state) const
{
	return static_cast<int>(std::count_if(mOrders.cbegin(), mOrders.cend(), [state](const ScanOrder &order) { return order.state == state; }));
}

QStringList ScanQueue::newNames() const
{
	QStringList result;

	for(const ScanOrder &order : mOrders) if(order.isOpen() && (order.medium == 0)) result << order.name;
	return result;
}

quint64 ScanQueue::add(ScanOrder order)
{
	order.number = ++mLast;
	mOrders << order;
	save();
	emit changed();
	return order.number;
}

void ScanQueue::change(quint64 number, const std::function<void(ScanOrder &)> &change)
{
	const int index = indexOf(number);

	if(index < 0) return;
	change(mOrders[index]);
	save();
	emit changed();
}

void ScanQueue::remove(quint64 number)
{
	if(mOrders.removeIf([number](const ScanOrder &order) { return order.number == number; }) == 0) return;
	save();
	emit changed();
}

void ScanQueue::renameMedium(DataBase::Id medium, const QString &name)
{
	bool other = false;

	for(ScanOrder &order : mOrders) {
		if((medium == 0) || (order.medium != medium) || (order.name == name)) continue;
		order.name = name;
		other	   = true;
	}
	if(!other) return;
	save();
	emit changed();
}

void ScanQueue::removeMedium(DataBase::Id medium)
{
	if(mOrders.removeIf([medium](const ScanOrder &order) { return (order.medium == medium) && (medium != 0); }) == 0) return;
	save();
	emit changed();
}

void ScanQueue::move(quint64 number, int by)
{
	const int index = indexOf(number), target = index + by;

	if((index < 0) || (target < 0) || (target >= mOrders.size())) return;
	mOrders.move(index, target);
	save();
	emit changed();
}

void ScanQueue::removeFinished()
{
	if(mOrders.removeIf([](const ScanOrder &order) { return !order.isOpen(); }) == 0) return;
	save();
	emit changed();
}

void ScanQueue::setAll(ScanOrder::State from, ScanOrder::State to)
{
	for(ScanOrder &order : mOrders) {
		if(order.state != from) continue;
		order.state	  = to;
		order.missing = false;
		order.disks.clear();		// it may be somewhere else by the time it goes on
	}
	save();
	emit changed();
}

void ScanQueue::showProgress(quint64 number, const QString &text, const QString &item, const QString &details, double fraction)
{
	const int index = indexOf(number);

	if(index < 0) return;
	mOrders[index].text		= text;
	mOrders[index].item		= item;
	mOrders[index].details	= details;
	mOrders[index].fraction = fraction;
	emit progressed(number);
}
