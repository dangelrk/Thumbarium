// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "foldermodel.h"

#include "icons.h"
#include "naturalorder.h"

#include <QSqlError>

#include <algorithm>

static const int Page = 20000;

FolderTree::FolderTree()
{
	mNodes.append(Node());
	mIndex.insert(FolderRecord::TopLevel, 0);
}

bool FolderTree::load(const CatalogReader::Reading &reading)
{
	QList<DataBase::Id> parents = {0};
	DataBase::Id		last	= 0;

	*this = FolderTree();
	QSqlQuery query = reading.db.newQuery();
	query.setForwardOnly(true);
	if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return false;
	mHighest = query.value(0).toLongLong();
	query.finish();
	query.prepare("SELECT id, parent, name, type, token FROM Folder WHERE id > ? ORDER BY id LIMIT ?");
	for(int count = Page; count == Page;) {
		if(reading.isStopped()) return false;
		query.bindValue(0, last);
		query.bindValue(1, Page);
		if(!query.exec()) return false;
		for(count = 0; query.next(); count++) {
			Node node;
			last	  = query.value(0).toLongLong();
			node.id	  = last;
			node.name = query.value(2).toString();
			node.type = static_cast<FolderRecord::Type>(query.value(3).toInt());
			if(!query.isNull(4)) mTokens.insert(last, query.value(4).toString());
			parents << query.value(1).toLongLong();
			mIndex.insert(last, static_cast<int>(mNodes.size()));
			mNodes.append(node);
		}
		if(query.lastError().isValid()) return false;
		query.finish();
	}

	const NaturalOrder			  order;
	std::vector<QCollatorSortKey> names;
	names.reserve(mNodes.size());
	for(const Node &node : std::as_const(mNodes)) names.push_back(order.key(node.name));

	for(int i = 1; i < mNodes.size(); i++) {
		int parent = find(parents.at(i));
		if((parent < 0) || (parent == i)) parent = 0;
		mNodes[i].parent = parent;
		mNodes[parent].children.append(i);
	}
	for(Node &node : mNodes) {
		std::sort(node.children.begin(), node.children.end(), [&names](int a, int b) {
			const int result = names[a].compare(names[b]);
			return (result != 0) ? (result < 0) : (a < b);
		});
	}
	for(qsizetype i = 0; i < mNodes.size(); i++) {
		const QList<int> children = mNodes.at(i).children;
		for(int row = 0; row < children.size(); row++) mNodes[children.at(row)].row = row;
	}

	return true;
}

QString FolderTree::path(DataBase::Id id, const QString &separator) const
{
	QStringList names;

	// a damaged catalog may have folders inside each other
	for(int i = find(id); (i > 0) && (names.size() < 1000); i = mNodes.at(i).parent) names.prepend(mNodes.at(i).name);
	return names.join(separator);
}

DataBase::Id FolderTree::medium(DataBase::Id id) const
{
	int i = find(id);

	for(int depth = 0; (i > 0) && (mNodes.at(i).parent > 0); i = mNodes.at(i).parent) if(++depth > 1000) return FolderRecord::TopLevel;
	return (i > 0) ? mNodes.at(i).id : FolderRecord::TopLevel;
}

QSet<DataBase::Id> FolderTree::below(DataBase::Id id) const
{
	QSet<DataBase::Id> result;
	QList<int>		   todo;

	if(find(id) >= 0) todo << find(id);
	while(!todo.isEmpty()) {
		const Node &node = mNodes.at(todo.takeLast());
		if(result.contains(node.id)) continue;
		result << node.id;
		todo << node.children;
	}
	return result;
}

bool FolderTree::isSame(const FolderTree &other) const
{
	return (mTokens == other.mTokens) && std::equal(mNodes.cbegin(), mNodes.cend(), other.mNodes.cbegin(), other.mNodes.cend(), [](const Node &a, const Node &b) {
		return (a.id == b.id) && (a.parent == b.parent) && (a.type == b.type) && (a.name == b.name);
	});
}

FolderModel::FolderModel(QObject *parent) : QAbstractItemModel(parent), mTree(std::make_shared<FolderTree>())
{
}

void FolderModel::setTree(const FolderTreePointer &tree)
{
	beginResetModel();
	mTree = tree;
	sumUp();
	endResetModel();
}

void FolderModel::setHits(const QHash<DataBase::Id, qint64> &hits)
{
	if(hits == mHits) return;

	// the numbers make the names longer, so the view has to measure them again
	emit layoutAboutToBeChanged();
	mHits = hits;
	sumUp();
	emit layoutChanged();
}

void FolderModel::sumUp()
{
	const QList<FolderTree::Node> &nodes = mTree->nodes();

	mSums.clear();
	if(mHits.isEmpty()) return;
	mSums.resize(nodes.size());
	for(auto it = mHits.cbegin(); it != mHits.cend(); ++it) {
		// a damaged catalog may have folders inside each other
		int depth = 0;
		for(int i = mTree->find(it.key()); (i >= 0) && (depth < 1000); i = nodes.at(i).parent, depth++) mSums[i] += it.value();
	}
}

QModelIndex FolderModel::find(DataBase::Id id) const
{
	const int node = mTree->find(id);

	return (node < 0) ? QModelIndex() : createIndex(mTree->nodes().at(node).row, 0, static_cast<quintptr>(node));
}

void FolderModel::updateIcons()
{
	mIcons.clear();
}

QModelIndex FolderModel::index(int row, int column, const QModelIndex &parent) const
{
	if((column != 0) || (row < 0) || (row >= rowCount(parent))) return QModelIndex();
	if(!parent.isValid()) return createIndex(0, 0, quintptr(0));
	return createIndex(row, 0, static_cast<quintptr>(mTree->nodes().at(static_cast<qsizetype>(parent.internalId())).children.at(row)));
}

QModelIndex FolderModel::parent(const QModelIndex &index) const
{
	if(!index.isValid() || (index.internalId() == 0)) return QModelIndex();

	const int parent = mTree->nodes().at(static_cast<qsizetype>(index.internalId())).parent;
	return createIndex(mTree->nodes().at(parent).row, 0, static_cast<quintptr>(parent));
}

int FolderModel::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? static_cast<int>(mTree->nodes().at(static_cast<qsizetype>(parent.internalId())).children.size()) : 1;
}

int FolderModel::columnCount(const QModelIndex &) const
{
	return 1;
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
	if(!index.isValid()) return QVariant();

	const FolderTree::Node &node = mTree->nodes().at(static_cast<qsizetype>(index.internalId()));
	switch(role) {
		case Qt::DisplayRole: return (index.internalId() == 0) ? tr("All media") : node.name;
		case IdRole:		  return node.id;
		case HitsRole:		  return (mSums.value(static_cast<qsizetype>(index.internalId())) > 0) ? QVariant(mSums.at(static_cast<qsizetype>(index.internalId()))) : QVariant();
		case Qt::DecorationRole:
			if(!mIcons.contains(node.type)) mIcons.insert(node.type, Icons::get(Icons::forFolder(node.type)));
			return mIcons.value(node.type);
		default: return QVariant();
	}
}
