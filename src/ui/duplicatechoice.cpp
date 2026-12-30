// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "duplicatechoice.h"

#include "appsettings.h"
#include "sealedtext.h"
#include "duplicates.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSet>

#include <algorithm>

static QString keyOf(const QString &catalog)
{
	// asked for each time the folders are loaded, and a drive that is gone would take long
	static QMutex				   mutex;
	static QHash<QString, QString> known;
	QMutexLocker				   lock(&mutex);
	if(const auto found = known.constFind(catalog); found != known.cend()) return *found;

	const QFileInfo file(catalog);
	const bool		there = !file.canonicalFilePath().isEmpty();
	const QString	path = !there ? file.absoluteFilePath() : file.canonicalFilePath();
	const QString	key = "duplicates/" + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
	if(there) known.insert(catalog, key);
	return key;
}

// A medium that was imported has no number, only a name
static QString nameOf(const FolderTree &tree, DataBase::Id medium)
{
	return tree.token(medium).isEmpty() ? "name:" + tree.path(medium) : tree.token(medium);
}

static QJsonObject read(const QString &catalog)
{
	return QJsonDocument::fromJson(SealedText::open(AppSettings().value(keyOf(catalog)).toString()).toUtf8()).object();
}

DuplicateChoice::DuplicateChoice() : exceptions(Duplicates::usualExceptions())
{
}

DuplicateChoice DuplicateChoice::load(const QString &catalog, const FolderTree &tree)
{
	DuplicateChoice	  result;
	const QJsonObject stored = read(catalog);

	if(stored.isEmpty()) return result;
	result.similar = stored.value("similar").toBool();
	result.apart = stored.value("apart").toBool();
	result.exceptions.clear();
	const QJsonArray names = stored.value("exceptions").toArray();
	for(const QJsonValue &name : names) result.exceptions << name.toString();

	QHash<QString, int> media;
	const QList<int>	top = tree.nodes().constFirst().children;
	for(int node : top) media.insert(nameOf(tree, tree.nodes().at(node).id), node);
	const QJsonArray folders = stored.value("folders").toArray();
	for(const QJsonValue &value : folders) {
		const QJsonObject folder = value.toObject();
		if(folder.value("medium").toString().isEmpty()) {
			result.folders.insert(FolderRecord::TopLevel, folder.value("ticked").toBool());
			continue;
		}
		int				 node = media.value(folder.value("medium").toString(), -1);
		const QJsonArray path = folder.value("path").toArray();
		for(const QJsonValue &name : path) {
			if(node < 0) break;
			const QList<int> children = tree.nodes().at(node).children;
			const auto		 found	  = std::find_if(children.cbegin(), children.cend(), [&](int child) { return tree.nodes().at(child).name == name.toString(); });
			node = (found == children.cend()) ? -1 : *found;
		}
		if(node >= 0) result.folders.insert(tree.nodes().at(node).id, folder.value("ticked").toBool());
	}
	return result;
}

void DuplicateChoice::save(const QString &catalog, const FolderTree &tree) const
{
	QJsonArray	  list;
	QSet<QString> known;
	const auto	 &nodes = tree.nodes();

	for(int node : nodes.constFirst().children) known << nameOf(tree, nodes.at(node).id);
	const QJsonArray before = read(catalog).value("folders").toArray();
	for(const QJsonValue &folder : before) {
		const QString medium = folder.toObject().value("medium").toString();
		if(!medium.isEmpty() && !known.contains(medium)) list << folder;
	}
	for(auto it = folders.cbegin(); it != folders.cend(); ++it) {
		const int node = tree.find(it.key());
		if(node < 0) continue;
		QStringList path;
		int			medium = node;
		for(int i = node; (i > 0) && (path.size() < 1000); i = nodes.at(i).parent) {
			medium = i;
			path.prepend(nodes.at(i).name);
		}
		if(!path.isEmpty()) path.removeFirst();		// the medium itself
		list << QJsonObject{{"medium", (node == 0) ? QString() : nameOf(tree, nodes.at(medium).id)}, {"path", QJsonArray::fromStringList(path)}, {"ticked", it.value()}};
	}
	AppSettings().setValue(keyOf(catalog), SealedText::seal(QString::fromUtf8(QJsonDocument(QJsonObject{{"folders", list}, {"exceptions", QJsonArray::fromStringList(exceptions)}, {"similar", similar}, {"apart", apart}}).toJson(QJsonDocument::Compact))));
}

void DuplicateChoice::forget(const QString &catalog)
{
	AppSettings().remove(keyOf(catalog));
}

// What is nearest to the folder decides
bool DuplicateChoice::takes(const FolderTree &tree, DataBase::Id folder) const
{
	int node = tree.find(folder);

	for(int depth = 0; (node >= 0) && (depth < 1000); depth++) {
		const FolderTree::Node &one	  = tree.nodes().at(node);
		const auto				found = folders.constFind(one.id);
		if(found != folders.cend()) return *found;
		if((node > 0) && exceptions.contains(one.name, Qt::CaseInsensitive)) return false;
		node = one.parent;
	}
	return true;
}

void DuplicateChoice::choose(const FolderTree &tree, DataBase::Id folder, bool ticked)
{
	const QSet<DataBase::Id> below = tree.below(folder);

	folders.removeIf([&below](const Folders::iterator &it) { return below.contains(it.key()); });
	if(takes(tree, folder) != ticked) folders.insert(folder, ticked);
}

QList<int> DuplicateChoice::series(const FolderTree &tree) const
{
	QList<int>					 result;
	QList<std::pair<int, bool>> open = {{0, folders.value(tree.nodes().constFirst().id, true)}};		// with whether it is ticked

	while(!open.isEmpty()) {
		const auto [node, ticked] = open.takeLast();
		for(int child : tree.nodes().at(node).children) {
			const FolderTree::Node &one = tree.nodes().at(child);
			// below a disk that nobody wants to see there may be a folder that is ticked again
			if(!exceptions.contains(one.name, Qt::CaseInsensitive)) open << std::pair(child, folders.value(one.id, ticked));
			else if(ticked || folders.value(one.id, false))			result << child;
		}
	}
	std::sort(result.begin(), result.end());
	return result;
}
