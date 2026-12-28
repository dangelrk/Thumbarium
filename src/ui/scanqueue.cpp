// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "scanqueue.h"

#include "appsettings.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

static QJsonObject toJson(const ScanOrder &order)
{
	QJsonObject volume{{"path", order.volume.path}, {"label", order.volume.label}, {"fileSystem", order.volume.fileSystem}, {"size", QString::number(order.volume.size)},
					   {"subPath", order.volume.subPath}, {"mark", order.volume.mark}, {"markName", order.volume.markName}, {"network", order.volume.network}};
	QJsonArray	serials;
	for(const QString &serial : order.volume.serials) serials << serial;
	volume.insert("serials", serials);

	QJsonObject result{{"name", order.name}, {"path", order.path}, {"volume", volume}, {"medium", QString::number(order.medium)}, {"token", order.token}, {"type", static_cast<int>(order.type)},
					   {"photos", static_cast<int>(order.photos)}, {"anyVolume", order.anyVolume}, {"retryFailed", order.retryFailed}, {"retryDamaged", order.retryDamaged}, {"contentOnly", order.contentOnly}, {"threads", order.threads}};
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
	order.photos = static_cast<ScanJob::Photos>(qBound(0, object.value("photos").toInt(), static_cast<int>(ScanJob::SmallOnly)));
	order.anyVolume	  = object.value("anyVolume").toBool();
	order.retryFailed = object.value("retryFailed").toBool();
	order.retryDamaged = object.value("retryDamaged").toBool();
	order.contentOnly = object.value("contentOnly").toBool();
	order.threads	  = qMax(0, object.value("threads").toInt());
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

void ScanQueue::open(const QString &catalog, bool isNew)
{
	mOrders.clear();
	mKey.clear();
	if(!catalog.isEmpty()) {
		const QFileInfo file(catalog);
		const QString	path = file.canonicalFilePath().isEmpty() ? file.absoluteFilePath() : file.canonicalFilePath();
		mKey = "orders/" + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
		if(isNew) {
			save();		// what is remembered was for the one before
		} else {
			const QJsonArray list = QJsonDocument::fromJson(AppSettings().value(mKey).toString().toUtf8()).array();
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
	else			   settings.setValue(mKey, QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact)));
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

void ScanQueue::showProgress(quint64 number, const QString &text, const QString &item, double fraction)
{
	const int index = indexOf(number);

	if(index < 0) return;
	mOrders[index].text		= text;
	mOrders[index].item		= item;
	mOrders[index].fraction = fraction;
	emit progressed(number);
}
