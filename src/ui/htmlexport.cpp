// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "htmlexport.h"

#include "filmtitle.h"
#include "detailpanel.h"
#include "entrydelegate.h"
#include "entrydetail.h"
#include "naturalorder.h"
#include "originalfile.h"
#include "thumbnailrecord.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QSqlError>
#include <QVariant>

#include <algorithm>
#include <vector>

static const int SearchPart = 20000;		// files in one script
static const int CardPictures = 4;

static const char *Style = R"css(
:root{--bg:#f6f7f9;--card:#fff;--text:#1d2127;--soft:#69717c;--line:#dfe3e8;--link:#1f66c1;--pic:#e9ecf0}
@media(prefers-color-scheme:dark){:root{--bg:#16181c;--card:#1f2227;--text:#e8eaed;--soft:#98a1ad;--line:#32363d;--link:#7db4ff;--pic:#2a2e35}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:15px/1.45 system-ui,"Segoe UI",Roboto,"Helvetica Neue",sans-serif}
a{color:var(--link);text-decoration:none}a:hover{text-decoration:underline}
header{position:sticky;top:0;z-index:5;display:flex;flex-wrap:wrap;gap:8px 20px;align-items:center;padding:10px 24px;background:var(--card);border-bottom:1px solid var(--line)}
header .home{font-weight:700;color:var(--text)}
header input{flex:1;min-width:180px;max-width:420px;margin-left:auto;padding:7px 12px;border:1px solid var(--line);border-radius:18px;background:var(--bg);color:var(--text);font:inherit}
main{max-width:1500px;margin:0 auto;padding:20px 24px 48px}
h1{margin:4px 0;font-size:26px;overflow-wrap:anywhere}h2{margin:28px 0 12px;font-size:18px}
.soft,footer{color:var(--soft)}footer{padding:16px 24px;border-top:1px solid var(--line);font-size:13px}
.bar{display:flex;flex-wrap:wrap;gap:8px 16px;align-items:center;justify-content:space-between;margin:12px 0}
.bar button,.pages a,.pages b{padding:5px 12px;border:1px solid var(--line);border-radius:6px;background:var(--card);color:var(--text);font:inherit;cursor:pointer}
.bar button.on,.pages b{background:var(--link);border-color:var(--link);color:var(--bg)}
.pages{display:flex;flex-wrap:wrap;gap:6px;margin:18px 0}
.cards{display:grid;grid-template-columns:repeat(auto-fill,minmax(210px,1fr));gap:16px}
.card{display:flex;flex-direction:column;overflow:hidden;border:1px solid var(--line);border-radius:10px;background:var(--card);color:var(--text)}
.card:hover,.tiles .file:hover{border-color:var(--link);text-decoration:none}
.card .mosaic{display:grid;grid-template-columns:1fr 1fr;grid-auto-rows:70px;gap:2px;height:142px;overflow:hidden;background:var(--pic)}
.card .mosaic.one{grid-template-columns:1fr;grid-auto-rows:142px}
.card img{width:100%;height:100%;object-fit:cover}
.card .text{padding:10px 12px}.card b{display:block;overflow-wrap:anywhere}
.card .none{display:grid;place-items:center;font-size:44px;color:var(--soft)}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(180px,1fr));gap:14px}
.file{color:var(--text)}
.tiles .file{display:flex;flex-direction:column;border:1px solid var(--line);border-radius:10px;overflow:hidden;background:var(--card)}
.pic{position:relative;display:grid;place-items:center;background:var(--pic);color:var(--soft);font-weight:700}
.tiles .pic{height:150px}.pic img{max-width:100%;max-height:100%;object-fit:contain}
.tiles .pic img{width:100%;height:150px}
.pic i{position:absolute;right:6px;bottom:6px;padding:0 6px;border-radius:4px;background:#000a;color:#fff;font:12px/18px system-ui,sans-serif}
.tiles .name{padding:8px 10px 2px;overflow-wrap:anywhere;font-weight:600;font-size:14px}
.tiles .tags{padding:0 10px}.tiles .size,.tiles .place{padding:0 10px;color:var(--soft);font-size:13px}.tiles .date{padding:0 10px 9px;color:var(--soft);font-size:13px}
.tags span{display:inline-block;margin:2px 4px 2px 0;padding:0 6px;border-radius:4px;font-size:11px;line-height:17px;font-weight:600}
.list{border:1px solid var(--line);border-radius:10px;overflow:hidden;background:var(--card)}
.list .file{display:grid;grid-template-columns:64px minmax(0,3fr) minmax(0,1.3fr) 100px 150px;gap:12px;align-items:center;padding:5px 12px;border-bottom:1px solid var(--line)}
.list .file:last-child{border:0}.list .file:hover{background:var(--bg);text-decoration:none}
.list .pic{height:44px;font-size:11px;border-radius:4px;overflow:hidden}.list .pic img{height:44px}.list .pic i{display:none}
.list .name{overflow-wrap:anywhere}.list .size{text-align:right}.list .size,.list .date,.list .place{color:var(--soft);font-size:13px}.list .place{grid-column:2/-1;margin-top:-10px}
.single{display:grid;grid-template-columns:minmax(0,2fr) minmax(280px,1fr);gap:28px;align-items:start}
.single .big img{display:block;max-width:100%;max-height:82vh;margin:0 auto;border-radius:8px}
.frames{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:10px}
.frames figure{margin:0}.frames img{width:100%;border-radius:6px;display:block}.frames figcaption{color:var(--soft);font-size:12px;text-align:center}
.single table{width:100%;border-collapse:collapse}.single td{padding:6px 10px 6px 0;border-bottom:1px solid var(--line);vertical-align:top;overflow-wrap:anywhere}
.single td:first-child{color:var(--soft);white-space:nowrap;overflow-wrap:normal}
.turn{display:flex;gap:16px;justify-content:space-between;margin:14px 0}
#found{display:none}#found.on{display:block}#found.on~*{display:none}
@media(max-width:800px){.single{grid-template-columns:1fr}.list .file{grid-template-columns:48px 1fr 80px}.list .tags,.list .date{display:none}main,header{padding-left:14px;padding-right:14px}}
@media print{header,.bar button,.pages,.turn{display:none}body{background:#fff;color:#000}.card,.tiles .file{break-inside:avoid}}
)css";

// The names come as data and are only ever put in as text
static const char *Script = R"js(
(function(){
var up=document.body.dataset.up||'',L=window.LABELS,lists=document.querySelectorAll('.files'),buttons=document.querySelectorAll('[data-view]');
function store(k,v){try{if(v===undefined)return localStorage.getItem(k);localStorage.setItem(k,v)}catch(e){}return null}
function view(v){lists.forEach(function(l){l.className='files '+v});buttons.forEach(function(b){b.classList.toggle('on',b.dataset.view===v)})}
view(store('view')||L.view);
buttons.forEach(function(b){b.onclick=function(){store('view',b.dataset.view);view(b.dataset.view)}});
document.addEventListener('keydown',function(e){
 if(e.target.tagName==='INPUT'||e.altKey||e.ctrlKey||e.metaKey)return;
 var a=document.getElementById(e.key==='ArrowLeft'?'before':e.key==='ArrowRight'?'next':'-');if(a)location.href=a.href});
var input=document.getElementById('search'),box=document.getElementById('found'),files=[],part=0,waiting=false,timer;
window.addFiles=function(f){files=files.concat(f)};
function more(){if(part>=L.parts){waiting=false;show();return}
 waiting=true;var s=document.createElement('script');s.src=up+'data/files'+(++part)+'.js';s.onload=s.onerror=function(){show();more()};document.head.appendChild(s)}
function place(i){var p=[];while(i>=0){p.unshift(FOLDERS[i][0]);i=FOLDERS[i][1]}return p.join(' / ')}
function show(){
 var words=input.value.normalize().toLowerCase().split(/\s+/).filter(Boolean);box.className=words.length?'on':'';if(!words.length)return;
 var count=0,list=document.createElement('div');list.className='list';
 for(var i=0;i<files.length;i++){var f=files[i],t=(f[0]+'\n'+f[3]).normalize().toLowerCase();
  if(!words.every(function(w){return t.indexOf(w)>=0}))continue;
  if(++count>300)continue;
  var a=document.createElement('a'),n=document.createElement('span'),p=document.createElement('span'),c=document.createElement('span');
  a.className='file';a.href=up+(L.pages?'files/'+Math.floor(f[1]/1000)+'/'+f[1]+'.html':FOLDERS[f[2]][2]);
  c.className='pic';if(f[4]){var m=document.createElement('img');m.src=up+'pictures/'+Math.floor(f[4]/1000)+'/'+f[4]+'.jpg';m.loading='lazy';m.alt='';c.appendChild(m)}
  n.className='name';n.textContent=f[0];p.className='place';p.textContent=place(f[2]);a.append(c,n,p);list.appendChild(a)}
 var h=document.createElement('h2');h.textContent=(count?L.found.replace('%1',count.toLocaleString()):waiting?'':L.nothing)+(waiting?' '+L.loading:'');
 box.replaceChildren(h,list)}
input.oninput=function(){if(!part&&!waiting){waiting=true;var s=document.createElement('script');s.src=up+'data/folders.js';s.onload=more;document.head.appendChild(s)}clearTimeout(timer);timer=setTimeout(show,120)};
if(input.value)input.oninput();
})();
)js";

static QString html(const QString &text)
{
	return text.toHtmlEscaped();
}

// A string for a script. Nothing in it can end the script or the string.
static QString quoted(const QString &text)
{
	QString result = "\"";

	for(const QChar c : text) {
		const ushort code = c.unicode();
		if((c == '"') || (c == '\\') || (c == '<') || (c == '>') || (c == '&') || (code < 0x20) || (code == 0x7f) || (code == 0x2028) || (code == 0x2029) || c.isSurrogate()) {
			result += QString("\\u%1").arg(code, 4, 16, QChar('0'));
		} else {
			result += c;
		}
	}
	return result + '"';
}

static QString part(DataBase::Id id)
{
	return QString::number(id / 1000) + '/' + QString::number(id);
}

static QString folderPage(DataBase::Id id)
{
	return "folder" + QString::number(id) + ".html";
}

static QString typePage(FileType::Generic type)
{
	return "type" + QString::number(static_cast<int>(type)) + ".html";
}

static QString sized(qint64 bytes)
{
	return QLocale().formattedDataSize(bytes);
}

static QString image(DataBase::Id picture, const QString &up = QString())
{
	return "<img loading=\"lazy\" alt=\"\" src=\"" + up + "pictures/" + part(picture) + ".jpg\">";
}

HtmlExport::HtmlExport(const QString &catalog, const Options &options, QObject *parent) : Job(parent), mCatalog(catalog), mOptions(options), mColors(Tags::palette())
{
}

QString HtmlExport::folderName(const QDir &target, const QString &title)
{
	QString name;

	for(const QChar c : title.trimmed()) name += ((c.unicode() < 0x20) || QString("<>:\"/\\|?*").contains(c)) ? QChar('_') : c;
	name = name.left(80).trimmed();
	while(name.endsWith('.')) name = name.chopped(1).trimmed();
	if(!OriginalFile::nameProblem(name).isEmpty()) name = "Thumbarium";
	for(int i = 1; i < 10000; i++) {
		const QString folder = (i == 1) ? name : name + QString(" (%1)").arg(i);
		if(!target.exists(folder)) return folder;
	}
	return QString();
}

bool HtmlExport::write(const QString &name, const QByteArray &content)
{
	const QString path = mRoot + '/' + name;
	QFile		  file(path);

	if(!file.open(QIODevice::WriteOnly)) {
		if(!QDir().mkpath(QFileInfo(path).path()) || !file.open(QIODevice::WriteOnly)) {
			mWriteError = file.errorString();
			return false;
		}
	}
	if((file.write(content) == content.size()) && file.flush()) return true;
	mWriteError = file.errorString();
	return false;
}

bool HtmlExport::load(DataBase &db)
{
	QSqlQuery query = db.newQuery();
	const NaturalOrder order;

	mFolders << Folder();		// all media
	mFolders[0].name = mOptions.title;
	mIndex.insert(FolderRecord::TopLevel, 0);

	QHash<DataBase::Id, QList<Folder>> children;
	QHash<DataBase::Id, DataBase::Id>  parents;
	QHash<DataBase::Id, Folder>		   all;
	query.setForwardOnly(true);
	if(!query.exec("SELECT id, parent, name, type FROM Folder")) return false;
	while(query.next()) {
		Folder folder;
		folder.id	= query.value(0).toLongLong();
		folder.name = query.value(2).toString();
		folder.type = static_cast<FolderRecord::Type>(query.value(3).toInt());
		const DataBase::Id parent = query.value(1).isNull() ? FolderRecord::TopLevel : query.value(1).toLongLong();
		children[parent] << folder;
		parents.insert(folder.id, parent);
		all.insert(folder.id, folder);
	}
	if(query.lastError().isValid()) return false;

	// a part of the catalog begins with its own folder
	if(mOptions.below != FolderRecord::TopLevel) {
		if(!all.contains(mOptions.below)) return true;
		children[FolderRecord::TopLevel] = {all.value(mOptions.below)};
	}
	for(int i = 0; i < mFolders.size(); i++) {
		const DataBase::Id id	= (i == 0) ? FolderRecord::TopLevel : mFolders.at(i).id;
		QList<Folder>	   list = children.take(id);
		std::vector<std::pair<QCollatorSortKey, int>> sorted;
		for(int k = 0; k < list.size(); k++) sorted.emplace_back(order.key(list.at(k).name), k);
		std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
		for(const auto &one : sorted) {
			Folder folder = list.at(one.second);
			folder.parent = i;
			mIndex.insert(folder.id, static_cast<int>(mFolders.size()));
			mFolders[i].folders << static_cast<int>(mFolders.size());
			mFolders << folder;
		}
	}

	if(!query.exec("SELECT id, folder, filename, generictype, filesize, mtime, status, error FROM Entry")) return false;
	while(query.next()) {
		if(isCancelled()) return true;
		File file;
		file.item.id	 = query.value(0).toLongLong();
		file.item.folder = query.value(1).toLongLong();
		if(!mIndex.contains(file.item.folder) || (!mOptions.files.isEmpty() && !mOptions.files.contains(file.item.id))) continue;
		file.item.name	   = query.value(2).toString();
		file.item.type	   = static_cast<FileType::Generic>(query.value(3).toInt());
		file.item.size	   = query.value(4).toLongLong();
		file.item.modified = query.value(5).toLongLong();
		file.item.time	   = file.item.modified;
		file.item.status   = static_cast<EntryRecord::Status>(query.value(6).toInt());
		file.error		   = query.value(7).toString();
		file.item.key	   = order.key(file.item.name);
		mFiles << file;
	}
	if(query.lastError().isValid()) return false;

	std::sort(mFiles.begin(), mFiles.end(), [](const File &a, const File &b) {
		const int compared = a.item.key->compare(*b.item.key);
		return (compared != 0) ? (compared < 0) : (a.item.id < b.item.id);
	});
	for(int i = 0; i < mFiles.size(); i++) mFolders[mIndex.value(mFiles.at(i).item.folder)].files << i;
	return true;
}

QString HtmlExport::pathOf(int folder) const
{
	QStringList names;

	for(int i = folder; i > 0; i = mFolders.at(i).parent) names.prepend(mFolders.at(i).name);
	return names.join(" / ");
}

QString HtmlExport::trail(int folder, const QString &up, bool withLast) const
{
	QStringList links;

	for(int i = withLast ? folder : mFolders.at(folder).parent; i > 0; i = mFolders.at(i).parent) links.prepend("<a href=\"" + up + folderPage(mFolders.at(i).id) + "\">" + html(mFolders.at(i).name) + "</a>");
	links.prepend("<a href=\"" + up + "index.html\">" + html(tr("Overview")) + "</a>");
	return "<nav class=\"soft\">" + links.join(" / ") + "</nav>";
}

QString HtmlExport::page(const QString &heading, const QString &body, const QString &up) const
{
	const QString language = (QLocale::system().language() == QLocale::German) ? "de" : "en";		// as in main(): that of the texts

	return "<!DOCTYPE html>\n<html lang=\"" + html(language) + "\">\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>" + html(heading)
		   + "</title>\n<link rel=\"stylesheet\" href=\"" + up + "style.css\">\n</head>\n<body data-up=\"" + up + "\">\n<header><a class=\"home\" href=\"" + up + "index.html\">" + html(mOptions.title)
		   + "</a><input id=\"search\" type=\"search\" placeholder=\"" + html(tr("Search")) + "\" aria-label=\"" + html(tr("Search")) + "\"></header>\n<main>\n<section id=\"found\"></section>\n" + body
		   + "</main>\n<footer>" + html(tr("Made with Thumbarium on %1").arg(QLocale().toString(QDate::currentDate(), QLocale::ShortFormat))) + "</footer>\n<script src=\"" + up + "labels.js\"></script>\n<script src=\"" + up + "script.js\"></script>\n</body>\n</html>\n";
}

QString HtmlExport::tags(const EntryModel::Item &item) const
{
	QString			 result;
	const QList<Tag> all = Tags::of(item) + Tags::versions(item);

	for(const Tag &tag : all) {
		const QColor color = Tags::color(tag, mColors);
		result += "<span style=\"background:" + color.name() + ";color:" + Tags::textColor(color).name() + "\">" + html(tag.text) + "</span>";
	}
	return result;
}

QString HtmlExport::tile(const File &file, bool place) const
{
	const EntryModel::Item &item = file.item;
	const QString suffix = FileType::suffix(item.name).left(8).toUpper();
	QString		  result = mOptions.pages ? "<a class=\"file\" href=\"files/" + part(item.id) + ".html\">" : QString("<div class=\"file\">");

	result += "<span class=\"pic\">" + ((file.picture != 0) ? image(file.picture) : html(suffix.isEmpty() ? QString("?") : suffix));
	const QString badge = EntryDelegate::badge(item);
	if(!badge.isEmpty() && (file.picture != 0)) result += "<i>" + html(badge) + "</i>";
	result += "</span><span class=\"name\">" + html(item.name) + "</span><span class=\"tags\">" + tags(item) + "</span><span class=\"size\">" + html(sized(item.size)) + "</span><span class=\"date\">"
			  + ((item.time > 0) ? html(QLocale().toString(QDateTime::fromSecsSinceEpoch(item.time).date(), QLocale::ShortFormat)) : QString()) + "</span>";
	if(place) result += "<span class=\"place\">" + html(pathOf(mIndex.value(item.folder))) + "</span>";
	return result + (mOptions.pages ? "</a>\n" : "</div>\n");
}

QString HtmlExport::card(int folder) const
{
	const Folder &one	 = mFolders.at(folder);
	QString		  result = "<a class=\"card\" href=\"" + folderPage(one.id) + "\">";

	if(one.pictures.isEmpty()) {
		result += "<span class=\"mosaic one none\">&#128193;</span>";
	} else {
		const bool several = (one.pictures.size() >= CardPictures);
		result += several ? "<span class=\"mosaic\">" : "<span class=\"mosaic one\">";
		for(DataBase::Id picture : one.pictures.mid(0, several ? CardPictures : 1)) result += image(picture);
		result += "</span>";
	}
	return result + "<span class=\"text\"><b>" + html(one.name) + "</b><span class=\"soft\">" + html(tr("%n file(s)", nullptr, static_cast<int>(one.count)) + ", " + sized(one.size)) + "</span></span></a>\n";
}

// The pictures of a file, its own page, and what the search has to know about it
bool HtmlExport::writeFile(DataBase &db, int number, int before, int next, QStringList &names)
{
	File			 &file = mFiles[number];
	EntryModel::Item &item = file.item;
	EntryDetail		  detail;
	EntryMeta::Values own;
	const bool		  known = detail.load(&db, item.id);
	if(item.type == FileType::GT_VIDEO) item.marks = FilmTitle::of(item.name).marks;
	if(!mOptions.positions) {
		detail.latitude.reset();
		detail.longitude.reset();
	}

	if(!EntryMeta::load(&db, item.id, own)) {
		mWriteError = tr("The catalog cannot be read.");
		return false;
	}
	if(known) {
		const QDateTime taken = QDateTime::fromString(detail.taken, Qt::ISODate);
		if(taken.isValid()) item.time = taken.toSecsSinceEpoch();
		item.codec	  = detail.codec;
		item.audio	  = detail.audio;
		item.width	  = detail.width;
		item.height	  = detail.height;
		item.duration = detail.durationMs;
		item.pages	  = detail.pages;
		item.cover	  = (detail.cover != item.id) ? detail.cover : 0;
		const EntryMeta::Values values = detail.values(item.type == FileType::GT_AUDIO);
		for(const EntryMeta::Value &value : values) if(EntryDetail::isSearched(value.name)) names << value.value;
	}
	for(const EntryMeta::Value &value : std::as_const(own)) names << value.value;

	// Songs of an album share one picture, it is written once
	const DataBase::Id source = item.source();
	QString			   large, frames;
	if(!mSources.contains(source) || mOptions.large) {
		QSqlQuery query = db.newQuery();
		const bool written = mSources.contains(source);
		bool	   thumb   = mSources.value(source, false);
		ThumbnailRecord::prepareFullSelectQueryByEntry(query, source);
		if(!query.exec()) {
			mWriteError = tr("The catalog cannot be read.");
			return false;
		}
		while(query.next()) {
			const auto kind = static_cast<MediaPreview::Kind>(query.value(3).toInt());
			if((kind != MediaPreview::Thumb) && !(mOptions.pages && mOptions.large)) continue;
			const QString name = "pictures/" + part(source) + ((kind == MediaPreview::Thumb) ? QString() : (kind == MediaPreview::Large) ? QString("-large") : "-" + QString::number(query.value(4).toInt())) + ".jpg";
			if(mDamaged.contains(name)) continue;
			if(!written) {
				ThumbnailRecord record(&db);
				record.setFromQuery(query);
				if(record.getPreview().jpeg.isEmpty()) {
					mDamaged << name;
					continue;
				}
				if(!write(name, record.getPreview().jpeg)) return false;
			}
			if(kind == MediaPreview::Thumb) thumb = true;
			if(kind == MediaPreview::Large) large = name;
			if(kind == MediaPreview::Frame) frames += "<figure><a href=\"../../" + name + "\"><img loading=\"lazy\" alt=\"\" src=\"../../" + name + "\"></a><figcaption>" + EntryDelegate::formatDuration(query.value(5).toLongLong()) + "</figcaption></figure>\n";
		}
		mSources.insert(source, thumb);
	}
	if(mSources.value(source, false)) file.picture = source;
	if(!mOptions.pages) return true;

	const QString up	 = "../../";
	const int	  folder = mIndex.value(item.folder);
	QString		  body	 = trail(folder, up, true) + "<h1>" + html(item.name) + "</h1>\n<p class=\"tags\">" + tags(item) + "</p>\n<div class=\"turn\">";
	body += (before >= 0) ? "<a id=\"before\" href=\"" + up + "files/" + part(mFiles.at(before).item.id) + ".html\">&#8592; " + html(mFiles.at(before).item.name) + "</a>" : QString("<span></span>");
	body += (next >= 0) ? "<a id=\"next\" href=\"" + up + "files/" + part(mFiles.at(next).item.id) + ".html\">" + html(mFiles.at(next).item.name) + " &#8594;</a>" : QString("<span></span>");
	body += "</div>\n<div class=\"single\"><div class=\"big\">";
	if(!frames.isEmpty())	   body += "<div class=\"frames\">" + frames + "</div>";
	else if(!large.isEmpty())  body += "<a href=\"" + up + large + "\"><img alt=\"\" src=\"" + up + large + "\"></a>";
	else if(file.picture != 0) body += image(file.picture, up);
	else					   body += "<p class=\"soft\">" + html(tr("There is no preview of this file.")) + "</p>";
	body += "</div>\n<table>";
	const auto row = [&body](const QString &label, const QString &text, const QString &link = QString()) {
		const QString value = html(text).replace('\n', "<br>");
		body += "<tr><td>" + html(label) + "</td><td>" + (link.isEmpty() ? value : "<a target=\"_blank\" rel=\"noopener\" href=\"" + html(link) + "\">" + value + "</a>") + "</td></tr>\n";
	};
	row(tr("Place:"), pathOf(folder));
	row(tr("Size:"), sized(item.size));
	const DetailPanel::Rows rows = DetailPanel::rows(item, known ? &detail : nullptr, own, item.modified, file.error, mOptions.map);
	for(const auto &one : rows) row(one.label, one.text, one.link);
	body += "</table></div>\n";
	return write("files/" + part(item.id) + ".html", page(item.name, body, up).toUtf8());
}

// One or more pages with the same files as tiles or as a list
bool HtmlExport::writeList(const QString &name, const QString &heading, const QString &above, const QList<int> &files, bool places)
{
	const int	  each	= qMax(1, mOptions.perPage);
	const int	  pages = qMax(1, static_cast<int>((files.size() + each - 1) / each));
	const QString stem	= name.chopped(5);
	const auto	  link	= [&](int number) { return (number == 0) ? name : stem + "-" + QString::number(number + 1) + ".html"; };

	for(int i = 0; i < pages; i++) {
		QString body = above, turn;
		if(isCancelled()) return true;
		if(pages > 1) {
			turn = "<div class=\"pages\">";
			for(int k = 0; k < pages; k++) {
				// the first, the last and some around this one
				if((k != 0) && (k != pages - 1) && (qAbs(k - i) > 4)) {
					if(qAbs(k - i) == 5) turn += "<span>...</span>";
					continue;
				}
				turn += (k == i) ? "<b>" + QString::number(k + 1) + "</b>" : "<a href=\"" + link(k) + "\">" + QString::number(k + 1) + "</a>";
			}
			turn += "</div>\n";
		}
		if(!files.isEmpty()) {
			body += "<div class=\"bar\"><h2>" + html(tr("%n file(s)", nullptr, static_cast<int>(files.size()))) + "</h2><span><button data-view=\"tiles\">" + html(tr("Tiles")) + "</button> <button data-view=\"list\">" + html(tr("List")) + "</button></span></div>\n";
			body += turn + (mOptions.list ? "<div class=\"files list\">\n" : "<div class=\"files tiles\">\n");
			for(int k = i * each; k < qMin<qsizetype>(files.size(), (i + 1) * each); k++) body += tile(mFiles.at(files.at(k)), places);
			body += "</div>\n" + turn;
		}
		if(!write(link(i), page(heading, body, QString()).toUtf8())) return false;
	}
	return true;
}

bool HtmlExport::writeOverviews()
{
	for(int i = static_cast<int>(mFolders.size()) - 1; i >= 0; i--) {
		Folder &folder = mFolders[i];
		QList<DataBase::Id> pictures;
		for(int number : std::as_const(folder.files)) {
			const File &file = mFiles.at(number);
			folder.count++;
			folder.size += file.item.size;
			if((pictures.size() < CardPictures) && (file.picture != 0) && !pictures.contains(file.picture)) pictures << file.picture;
		}
		// one of each folder below is a better impression than four of the first
		for(int round = 0; round < CardPictures; round++) {
			for(int child : std::as_const(folder.folders)) {
				const QList<DataBase::Id> &others = mFolders.at(child).pictures;
				if((pictures.size() < CardPictures) && (round < others.size()) && !pictures.contains(others.at(round))) pictures << others.at(round);
			}
		}
		for(int child : std::as_const(folder.folders)) {
			folder.count += mFolders.at(child).count;
			folder.size += mFolders.at(child).size;
		}
		folder.pictures = pictures;
	}

	const auto cards = [this](const Folder &folder, const QString &heading) {
		QString result;
		for(int child : folder.folders) if(mFolders.at(child).count > 0) result += card(child);
		return result.isEmpty() ? result : "<h2>" + html(heading) + "</h2>\n<div class=\"cards\">\n" + result + "</div>\n";
	};
	const auto summary = [](qint64 count, qint64 size) { return "<p class=\"soft\">" + html(tr("%n file(s)", nullptr, static_cast<int>(count)) + ", " + sized(size)) + "</p>\n"; };

	for(int i = 1; i < mFolders.size(); i++) {
		const Folder &folder = mFolders.at(i);
		if(isCancelled()) return true;
		if(folder.count == 0) continue;
		mState.item = folder.name;
		report(mState);
		if(!writeList(folderPage(folder.id), folder.name, trail(i, QString(), false) + "<h1>" + html(folder.name) + "</h1>\n" + summary(folder.count, folder.size) + cards(folder, tr("Folders")), folder.files, false)) return false;
	}

	// one for each kind of file, over all folders
	QString kinds;
	QList<FileType::Generic> types = FileType::groups();
	types << FileType::GT_UNKNOWN;
	for(FileType::Generic type : std::as_const(types)) {
		QList<int> files;
		qint64	   size	   = 0;
		QList<DataBase::Id> pictures;
		for(int i = 0; i < mFiles.size(); i++) {
			const File &file = mFiles.at(i);
			if(file.item.type != type) continue;
			files << i;
			size += file.item.size;
			if((pictures.size() < CardPictures) && (file.picture != 0) && !pictures.contains(file.picture)) pictures << file.picture;
		}
		if(files.isEmpty()) continue;
		if(isCancelled()) return true;
		const QString name = (type == FileType::GT_UNKNOWN) ? tr("Other files") : FileType::name(type);
		if(!writeList(typePage(type), name, trail(0, QString(), true) + "<h1>" + html(name) + "</h1>\n" + summary(files.size(), size), files, true)) return false;
		const bool several = (pictures.size() >= CardPictures);
		kinds += "<a class=\"card\" href=\"" + typePage(type) + "\">";
		if(!pictures.isEmpty()) {
			kinds += several ? "<span class=\"mosaic\">" : "<span class=\"mosaic one\">";
			for(DataBase::Id picture : pictures.mid(0, several ? CardPictures : 1)) kinds += image(picture);
			kinds += "</span>";
		}
		kinds += "<span class=\"text\"><b>" + html(name) + "</b><span class=\"soft\">" + html(tr("%n file(s)", nullptr, static_cast<int>(files.size())) + ", " + sized(size)) + "</span></span></a>\n";
	}

	const Folder &all = mFolders.constFirst();
	QString		  body = "<h1>" + html(mOptions.title) + "</h1>\n" + summary(all.count, all.size) + cards(all, (mOptions.below == FolderRecord::TopLevel) ? tr("Media") : tr("Folders"));
	if(!kinds.isEmpty()) body += "<h2>" + html(tr("By kind")) + "</h2>\n<div class=\"cards\">\n" + kinds + "</div>\n";
	return write("index.html", page(mOptions.title, body, QString()).toUtf8());
}

Job::Result HtmlExport::work()
{
	DataBase db;

	db.setFile(mCatalog);
	if(!db.init() || !db.open()) return fail(db.errorText());

	mState.step = tr("Reading the catalog ...");
	report(mState, true);
	if(!load(db)) return fail(tr("The catalog cannot be read."));
	if(isCancelled()) return Cancelled;
	if(mFiles.isEmpty()) return fail(tr("There is nothing to export."));

	// never into something that is there already
	const QDir target(mOptions.folder);
	for(int i = 0; mRoot.isEmpty(); i++) {
		const QString folder = folderName(target, mOptions.title);
		if(!folder.isEmpty() && target.mkdir(folder)) mRoot = target.absoluteFilePath(folder);
		else if(i > 5) return fail(tr("No folder can be made in %1.").arg(QDir::toNativeSeparators(mOptions.folder)));		// not only that another was faster
	}
	// what is only half there is of no use, and it is all ours
	const auto undo = [this](Result result) {
		QDir(mRoot).removeRecursively();
		mRoot.clear();
		return result;
	};
	const auto broken = [&] {
		undo(Failed);
		return fail(tr("The pages cannot be written: %1").arg(mWriteError));
	};

	mState.step	 = tr("Writing pages");
	mState.total = mFiles.size();
	int		   parts = 0, inPart = 0;
	QStringList lines;
	const auto flush  = [&] {
		if(lines.isEmpty()) return true;
		const bool ok = write("data/files" + QString::number(++parts) + ".js", ("addFiles([\n" + lines.join(",\n") + "\n]);\n").toUtf8());
		lines.clear();
		inPart = 0;
		return ok;
	};
	for(int i = 1; i < mFolders.size(); i++) {
		const QList<int> files = mFolders.at(i).files;
		for(qsizetype k = 0; k < files.size(); k++) {
			if(isCancelled()) return undo(Cancelled);
			QStringList names;
			const int	number = files.at(k);
			mState.item = mFiles.at(number).item.name;
			report(mState);
			if(!writeFile(db, number, (k > 0) ? files.at(k - 1) : -1, (k + 1 < files.size()) ? files.at(k + 1) : -1, names)) return broken();
			const File &file = mFiles.at(number);
			lines << QString("[%1,%2,%3,%4,%5]").arg(quoted(file.item.name), QString::number(file.item.id), QString::number(i), quoted(names.join('\n')), QString::number(file.picture));
			if((++inPart >= SearchPart) && !flush()) return broken();
			mState.count++;
			mState.fraction = 0.95 * mState.count / mState.total;
		}
	}
	if(!flush()) return broken();

	QStringList folders;
	for(const Folder &folder : std::as_const(mFolders)) folders << QString("[%1,%2,%3]").arg(quoted(folder.name), QString::number((folder.parent > 0) ? folder.parent : -1), quoted(folder.parent < 0 ? QString("index.html") : folderPage(folder.id)));
	const QString labels = QString("window.LABELS={view:%1,pages:%2,parts:%3,found:%4,nothing:%5,loading:%6};\n")
							   .arg(mOptions.list ? "\"list\"" : "\"tiles\"", mOptions.pages ? "true" : "false", QString::number(parts), quoted(tr("%1 found").arg("%1")), quoted(tr("Nothing found")), quoted(tr("Still searching ...")));
	mState.step = tr("Writing overviews");
	report(mState, true);
	if(!write("data/folders.js", ("window.FOLDERS=[\n" + folders.join(",\n") + "\n];\n").toUtf8()) || !write("labels.js", labels.toUtf8()) || !write("style.css", Style) || !write("script.js", Script) || !writeOverviews()) return broken();
	return isCancelled() ? undo(Cancelled) : Succeeded;
}
