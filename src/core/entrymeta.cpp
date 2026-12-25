// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrymeta.h"

#include <QDataStream>
#include <QHash>
#include <QIODevice>
#include <QSqlError>
#include <QVariant>

// In an encrypted catalog name and value are in "sealed" instead of their columns
static QByteArray context(DataBase::Id entry, int position)
{
	return "meta/" + QByteArray::number(entry) + "/" + QByteArray::number(position);
}

const char *EntryMeta::tableDefinition()
{
	return "CREATE TABLE Meta (entry INTEGER NOT NULL REFERENCES Entry (id) ON DELETE CASCADE, position INTEGER NOT NULL, name TEXT, value TEXT, sealed BLOB, PRIMARY KEY (entry, position)) WITHOUT ROWID";
}

bool EntryMeta::load(DataBase *db, DataBase::Id entry, Values &values, bool *damaged)
{
	QSqlQuery query = db->newQuery();

	values.clear();
	if(damaged != nullptr) *damaged = false;
	query.setForwardOnly(true);
	query.prepare("SELECT position, name, value, sealed FROM Meta WHERE entry = ? ORDER BY position");
	query.addBindValue(entry);
	if(!query.exec()) return false;
	while(query.next()) {
		Value value{query.value(1).toString(), query.value(2).toString()};
		if(!query.isNull(3)) {
			const QByteArray data = db->cipher().open(query.value(3).toByteArray(), context(entry, query.value(0).toInt())).value_or(QByteArray());
			QDataStream		 stream(data);
			stream.setVersion(QDataStream::Qt_6_0);
			stream >> value.name >> value.value;
			if((damaged != nullptr) && ((stream.status() != QDataStream::Ok) || value.name.isEmpty())) *damaged = true;
		}
		if(!value.name.isEmpty()) values << value;
	}
	return !query.lastError().isValid();
}

bool EntryMeta::save(DataBase *db, DataBase::Id entry, const Values &values)
{
	const bool secret = db->cipher().isActive();
	QSqlQuery  query  = db->newQuery();

	query.prepare("DELETE FROM Meta WHERE entry = ?");
	query.addBindValue(entry);
	if(!query.exec()) return false;

	query.prepare("INSERT INTO Meta (entry, position, name, value, sealed) VALUES (?, ?, ?, ?, ?)");
	for(int i = 0; i < values.size(); i++) {
		QByteArray data;
		if(secret) {
			QDataStream stream(&data, QIODevice::WriteOnly);
			stream.setVersion(QDataStream::Qt_6_0);		// the same with every Qt
			stream << values.at(i).name << values.at(i).value;
		}
		query.bindValue(0, entry);
		query.bindValue(1, i);
		query.bindValue(2, secret ? QVariant() : QVariant(values.at(i).name));
		query.bindValue(3, secret ? QVariant() : QVariant(values.at(i).value));
		query.bindValue(4, secret ? QVariant(db->cipher().seal(data, context(entry, i))) : QVariant());
		if(!query.exec()) return false;
	}
	return true;
}

static QStringList valuesOf(const EntryMeta::Values &values, const QString &name)
{
	QStringList result;

	for(const EntryMeta::Value &value : values) if(value.name == name) result << value.value;
	return result;
}

QList<EntryMeta::Field> EntryMeta::common(const QList<Values> &files)
{
	QList<Field>		result;
	QHash<QString, int> places;
	QHash<QString, int> counts;		// files that have it

	for(const Values &values : files) {
		QHash<QString, QStringList> own;
		QStringList					order;
		for(const Value &value : values) {
			if(!own.contains(value.name)) order << value.name;
			own[value.name] << value.value;
		}
		for(const QString &name : std::as_const(order)) {
			counts[name]++;
			const auto known = places.constFind(name);
			if(known == places.constEnd()) {
				places.insert(name, static_cast<int>(result.size()));
				result << Field{name, own.value(name), false};
			} else if(result.at(*known).values != own.value(name)) {
				result[*known].varied = true;
			}
		}
	}
	for(Field &field : result) {
		field.varied = field.varied || (counts.value(field.name) < files.size());
		if(field.varied) field.values.clear();
	}
	return result;
}

EntryMeta::Values EntryMeta::edited(const Values &values, const QList<Edit> &edits)
{
	Values result = values;

	for(const Edit &edit : edits) {
		Values		added;
		const QStringList before = valuesOf(result, edit.name);
		for(const QString &value : edit.values) if(!edit.add || !before.contains(value)) added << Value{edit.name, value};
		qsizetype place = result.size();
		if(!edit.add) {
			// they stay where the first one was
			for(qsizetype i = result.size() - 1; i >= 0; i--) {
				if(result.at(i).name != edit.name) continue;
				result.removeAt(i);
				place = i;
			}
		}
		for(const Value &value : std::as_const(added)) result.insert(place++, value);
	}
	return result;
}

bool EntryMeta::write(DataBase *db, const QList<EntryRef> &files, const QList<Edit> &edits, int &skipped, int *damaged)
{
	const int portion = 500;		// a scan may be waiting

	skipped = 0;
	if(damaged != nullptr) *damaged = 0;
	for(qsizetype i = 0; i < files.size(); i += portion) {
		if(!db->beginTransaction()) return false;
		bool ok = true;
		for(qsizetype k = i; ok && (k < qMin(files.size(), i + portion)); k++) {
			bool   same = false;
			Values values;
			ok = files.at(k).check(db, same);
			if(ok && !same) skipped++;
			if(!ok || !same) continue;
			bool broken = false;
			ok = load(db, files.at(k).id, values, &broken);
			if(ok && broken) {		// writing the others would remove for good what may still be saved
				if(damaged != nullptr) (*damaged)++;
				continue;
			}
			const Values after = edited(values, edits);
			if(ok && (after != values)) ok = save(db, files.at(k).id, after);
		}
		if(!ok || !db->commit()) {
			db->rollback();
			return false;
		}
	}
	return true;
}
