// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mainwin.h"

#include "appsettings.h"
#include "catalogjobs.h"
#include "cdcatimporter.h"
#include "icons.h"
#include "mediumwin.h"
#include "passwordwin.h"
#include "previewwin.h"
#include "progresswin.h"
#include "scanwin.h"
#include "settingswin.h"
#include "statisticswin.h"
#include "tagcolorswin.h"
#include "thumbnailrecord.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSemaphore>
#include <QSlider>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <memory>

static const int IdRole	  = Qt::UserRole + 1;
static const int TypeRole = Qt::UserRole + 2;

static const int FixedFilters = EntryModel::Unreadable + 1;		// file types follow in the list

// Message boxes would take a name like "<b>" for HTML
static QString plain(QString text)
{
	return text.replace('<', QChar(0x2039)).replace('>', QChar(0x203a));
}

MainWin::MainWin(QWidget *parent) : QMainWindow(parent)
{
	setWindowTitle("Thumbarium");
	resize(1360, 820);

	createActions();
	createWidgets();
	updateIcons();
	updateActions();
	updateCount();

	AppSettings settings;
	restoreGeometry(settings.value("geometry").toByteArray());
	mSplitter->restoreState(settings.value("splitter").toByteArray());
	mSize->setValue(settings.value("thumbSize", 160).toInt());
	setThumbSize(mSize->value());		// the slider only tells about changes
	mSort->setCurrentIndex(settings.value("sort", 0).toInt());
	mDescending->setChecked(settings.value("descending", false).toBool());
	mShowTags->setChecked(settings.value("showTags", true).toBool());
	mEnlarge->setChecked(settings.value("enlargePreview", true).toBool());
}

MainWin::~MainWin()
{
	delete mJob;		// cancels and waits
	mEntries->setDataBase(nullptr);
	if(mDB != nullptr) Cipher::forget(mDB->cipher().catalog());
	delete mDB;
}

void MainWin::createActions()
{
	const auto action = [this](const QString &text, const QKeySequence &key, auto slot) {
		QAction *result = new QAction(text, this);
		if(!key.isEmpty()) result->setShortcut(key);
		connect(result, &QAction::triggered, this, slot);
		return result;
	};

	mNew	  = action(tr("&New catalog ..."), QKeySequence::New, &MainWin::newCatalog);
	mOpen	  = action(tr("&Open catalog ..."), QKeySequence::Open, &MainWin::openCatalog);
	mAdd	  = action(tr("&Add medium ..."), QKeySequence("Ctrl+Shift+N"), &MainWin::addMedium);
	mRefresh  = action(tr("&Refresh medium"), QKeySequence("F5"), &MainWin::refreshMedium);
	mRetry	  = action(tr("Read &unreadable files again"), QKeySequence(), &MainWin::retryFailed);
	mEdit	  = action(tr("Re&name medium or change its type ..."), QKeySequence("F2"), &MainWin::editMedium);
	mMediumStatistics = action(tr("&Statistics of this medium ..."), QKeySequence("Ctrl+Shift+I"), &MainWin::showMediumStatistics);
	mRemove	  = action(tr("Remove &medium ..."), QKeySequence(), &MainWin::removeMedium);
	mImport	  = action(tr("&Import CdCat catalog ..."), QKeySequence(), &MainWin::importCdCat);
	mCompact  = action(tr("&Compact catalog"), QKeySequence(), &MainWin::compactCatalog);
	mSettings = action(tr("&Settings of this catalog ..."), QKeySequence(), &MainWin::editSettings);
	mPassword = action(tr("Change pass&word ..."), QKeySequence(), &MainWin::changePassword);
	mPassword->setMenuRole(QAction::NoRole);
	mQuit	  = action(tr("&Quit"), QKeySequence::Quit, &MainWin::close);
	mAbout	  = action(tr("&About Thumbarium"), QKeySequence(), &MainWin::about);
	mQuit->setMenuRole(QAction::QuitRole);
	mAbout->setMenuRole(QAction::AboutRole);
	mSettings->setMenuRole(QAction::NoRole);

	mPreview	  = action(tr("&Preview"), QKeySequence("Ctrl+P"), &MainWin::showPreview);
	mOpenOriginal = action(tr("&Open original"), QKeySequence("Ctrl+Return"), &MainWin::openOriginal);
	mOpenFolder	  = action(tr("Open &folder"), QKeySequence(), &MainWin::openFolder);

	mRecursive = new QAction(tr("Include &subfolders"), this);
	mRecursive->setCheckable(true);
	connect(mRecursive, &QAction::toggled, this, &MainWin::folderChanged);
	mDescending = new QAction(tr("&Descending"), this);
	mDescending->setCheckable(true);
	connect(mDescending, &QAction::toggled, this, &MainWin::sortingChanged);

	mShowTags = new QAction(tr("Show &tags"), this);
	mShowTags->setCheckable(true);
	mShowTags->setChecked(true);
	connect(mShowTags, &QAction::toggled, this, [this](bool show) { mDelegate->setShowTags(show); setThumbSize(mSize->value()); });
	mEnlarge = new QAction(tr("Preview in &full width"), this);
	mEnlarge->setCheckable(true);
	mEnlarge->setChecked(true);
	connect(mEnlarge, &QAction::toggled, this, [this](bool enlarge) { mDetail->preview()->setEnlarge(enlarge); });
	mTagColors = action(tr("&Colours of the tags ..."), QKeySequence(), &MainWin::editTagColors);
	mTagColors->setMenuRole(QAction::NoRole);

	mStatistics = action(tr("S&tatistics ..."), QKeySequence("Ctrl+I"), &MainWin::showStatistics);

	QMenu *catalog = menuBar()->addMenu(tr("&Catalog"));
	catalog->addActions({mNew, mOpen});
	catalog->addSeparator();
	catalog->addActions({mStatistics, mImport, mCompact, mSettings, mPassword});
	catalog->addSeparator();
	catalog->addAction(mQuit);
	menuBar()->addMenu(tr("&Medium"))->addActions({mAdd, mRefresh, mRetry, mEdit, mMediumStatistics, mRemove});
	QMenu *view = menuBar()->addMenu(tr("&View"));
	view->addActions({mRecursive, mDescending});
	view->addSeparator();
	view->addActions({mShowTags, mTagColors, mEnlarge});
	view->addSeparator();
	view->addActions({mPreview, mOpenOriginal, mOpenFolder});
	menuBar()->addMenu(tr("&Help"))->addAction(mAbout);

	QToolBar *bar = addToolBar(tr("Toolbar"));
	bar->setObjectName("toolbar");
	bar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
	bar->setMovable(false);
	bar->setIconSize(QSize(24, 24));
	bar->addActions({mNew, mOpen});
	bar->addSeparator();
	bar->addActions({mAdd, mRefresh, mRemove});
	bar->addSeparator();
	bar->addAction(mRecursive);
	setContextMenuPolicy(Qt::NoContextMenu);
}

void MainWin::createWidgets()
{
	mFolders  = new QStandardItemModel(this);
	mEntries  = new EntryModel(this);
	mDelegate = new EntryDelegate(this);

	mTree = new QTreeView;
	mTree->setModel(mFolders);
	mTree->setHeaderHidden(true);
	mTree->setUniformRowHeights(true);
	// long names can be reached by scrolling
	mTree->header()->setStretchLastSection(false);
	mTree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	mTree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	mTree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
	mTree->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
	mTree->setEditTriggers(QAbstractItemView::NoEditTriggers);
	mTree->setContextMenuPolicy(Qt::ActionsContextMenu);
	mTree->addActions({mRefresh, mRetry, mEdit, mMediumStatistics, mRemove});
	connect(mTree->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWin::folderChanged);

	mList = new QListView;
	mList->setModel(mEntries);
	mList->setObjectName("files");
	mList->setItemDelegate(mDelegate);
	mList->setViewMode(QListView::IconMode);
	mList->setMovement(QListView::Static);
	mList->setResizeMode(QListView::Adjust);
	mList->setUniformItemSizes(true);
	mList->setLayoutMode(QListView::Batched);
	mList->setBatchSize(1000);
	mList->setMouseTracking(true);
	mList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	mList->setContextMenuPolicy(Qt::ActionsContextMenu);
	mList->addActions({mPreview, mOpenOriginal, mOpenFolder});
	connect(mList->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWin::entryChanged);
	connect(mEntries, &QAbstractItemModel::modelReset, this, &MainWin::updateCount);
	connect(mList, &QListView::activated, this, &MainWin::showPreview);

	mHint = new QLabel(mList);
	mHint->setObjectName("hint");
	mHint->setAlignment(Qt::AlignCenter);
	mHint->setWordWrap(true);
	mHint->setEnabled(false);
	QVBoxLayout *overlay = new QVBoxLayout(mList);
	overlay->addWidget(mHint);
	mHint->setAttribute(Qt::WA_TransparentForMouseEvents);

	// search bar
	mSearch = new QLineEdit;
	mSearch->setMinimumWidth(180);
	mSearch->setObjectName("search");
	mSearch->setPlaceholderText(tr("Search in file names"));
	mSearch->setClearButtonEnabled(true);
	mRegex = mSearch->addAction(QIcon(), QLineEdit::TrailingPosition);
	mRegex->setObjectName("regex");
	mRegex->setCheckable(true);
	mRegex->setToolTip(tr("Search with a regular expression, e.g. ^IMG_\\d+\\.jpg$"));
	QTimer *delay = new QTimer(this);
	delay->setSingleShot(true);
	delay->setInterval(250);
	connect(mSearch, &QLineEdit::textChanged, delay, qOverload<>(&QTimer::start));
	connect(delay, &QTimer::timeout, this, &MainWin::filterChanged);
	connect(mRegex, &QAction::toggled, this, [this] { updateIcons(); filterChanged(); });
	QAction *find = new QAction(this);
	find->setShortcut(QKeySequence::Find);
	connect(find, &QAction::triggered, this, [this] { mSearch->setFocus(); mSearch->selectAll(); });
	addAction(find);

	mType = new QComboBox;
	mType->setObjectName("type");
	mType->setMaxVisibleItems(30);
	mType->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	mType->addItems({tr("All files"), tr("Photos and films"), tr("Photos"), tr("Films"), tr("Music"), tr("Documents"), tr("Unreadable files")});
	connect(mType, &QComboBox::currentIndexChanged, this, &MainWin::filterChanged);

	mUseDate = new QCheckBox(tr("Date:"));
	mFrom	 = new QDateEdit(QDate(2000, 1, 1));
	mTo		 = new QDateEdit(QDate::currentDate());
	for(QDateEdit *edit : {mFrom, mTo}) {
		edit->setCalendarPopup(true);
		edit->setEnabled(false);
		connect(edit, &QDateEdit::dateChanged, this, &MainWin::filterChanged);
		connect(mUseDate, &QCheckBox::toggled, edit, &QDateEdit::setEnabled);
	}
	connect(mUseDate, &QCheckBox::toggled, this, &MainWin::filterChanged);

	mSort = new QComboBox;
	mSort->setObjectName("sort");
	mSort->addItems({tr("By name"), tr("By date"), tr("By size"), tr("By type"), tr("By length")});
	connect(mSort, &QComboBox::currentIndexChanged, this, &MainWin::sortingChanged);

	mOrder = new QToolButton;
	mOrder->setObjectName("order");
	mOrder->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	mOrder->setToolTip(tr("Turn the order around"));
	connect(mOrder, &QToolButton::clicked, mDescending, &QAction::toggle);
	updateOrder();		// with its text at once, or the window grows later

	mSize = new QSlider(Qt::Horizontal);
	mSize->setRange(64, 320);
	mSize->setFixedWidth(120);
	mSize->setToolTip(tr("Size of the thumbnails"));
	connect(mSize, &QSlider::valueChanged, this, &MainWin::setThumbSize);

	// shorter if there is no room, the file types of a catalog must not make the window grow
	mType->setMinimumWidth(mType->fontMetrics().horizontalAdvance(tr("Documents")) + 48);

	QHBoxLayout *filter = new QHBoxLayout;
	filter->addWidget(mSearch, 1);
	filter->addWidget(mType);
	filter->addWidget(mUseDate);
	filter->addWidget(mFrom);
	filter->addWidget(new QLabel(QString::fromUtf8("\xe2\x80\x93")));
	filter->addWidget(mTo);
	filter->addSpacing(12);
	filter->addWidget(mSort);
	filter->addWidget(mOrder);

	QWidget		*center = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(center);
	column->setContentsMargins(0, 4, 0, 0);
	column->addLayout(filter);
	column->addWidget(mList, 1);

	mDetail = new DetailPanel;
	mDetail->preview()->setChooser([this](DataBase::Id entry, qint64 ms) { return chooseThumb(entry, ms); });
	connect(mDetail, &DetailPanel::previewRequested, this, &MainWin::showPreview);
	connect(mDetail, &DetailPanel::openRequested, this, &MainWin::openOriginal);

	mSplitter = new QSplitter;
	mSplitter->addWidget(mTree);
	mSplitter->addWidget(center);
	mSplitter->addWidget(mDetail);
	mSplitter->setSizes({240, 760, 280});
	mSplitter->setStretchFactor(1, 1);
	mSplitter->setCollapsible(1, false);
	setCentralWidget(mSplitter);

	mCount = new QLabel;
	statusBar()->addWidget(mCount, 1);
	statusBar()->addPermanentWidget(mSize);
}

void MainWin::setThumbSize(int size)
{
	mDelegate->setThumbSize(size);
	mList->setSpacing(2);		// also makes the view ask for the new size
	mList->doItemsLayout();
}

void MainWin::updateIcons()
{
	mNew->setIcon(Icons::get("database"));
	mOpen->setIcon(Icons::get("folder-open"));
	mAdd->setIcon(Icons::get("copy-plus"));
	mRefresh->setIcon(Icons::get("refresh-cw"));
	mRetry->setIcon(Icons::get("triangle-alert"));
	mEdit->setIcon(Icons::get("pencil"));
	mStatistics->setIcon(Icons::get("chart-pie"));
	mMediumStatistics->setIcon(Icons::get("chart-pie"));
	mRemove->setIcon(Icons::get("trash-2"));
	mImport->setIcon(Icons::get("import"));
	mCompact->setIcon(Icons::get("shrink"));
	mSettings->setIcon(Icons::get("settings"));
	mPassword->setIcon(Icons::get("lock"));
	mQuit->setIcon(Icons::get("log-out"));
	mAbout->setIcon(Icons::get("info"));
	// half visible while it is off; the colour of a selection is too dark on some systems
	const QColor text = palette().color(QPalette::Active, QPalette::Text), base = palette().color(QPalette::Active, QPalette::Base);
	const QColor off((text.red() + base.red()) / 2, (text.green() + base.green()) / 2, (text.blue() + base.blue()) / 2);
	mRegex->setIcon(Icons::pixmap("regex", 16, mRegex->isChecked() ? palette().color(QPalette::Active, QPalette::Link) : off, devicePixelRatioF()));
	mRecursive->setIcon(Icons::get("folder-tree"));
	mPreview->setIcon(Icons::get("image"));
	mOpenOriginal->setIcon(Icons::get("external-link"));
	mOpenFolder->setIcon(Icons::get("folder"));
	updateOrder();

	QHash<int, QIcon>	   icons;
	QList<QStandardItem *> todo = {mFolders->invisibleRootItem()};
	while(!todo.isEmpty()) {
		QStandardItem *item = todo.takeLast();
		for(int i = 0; i < item->rowCount(); i++) {
			QStandardItem *child = item->child(i);
			const int	   type	 = child->data(TypeRole).toInt();
			if(!icons.contains(type)) icons.insert(type, Icons::get(Icons::forFolder(static_cast<FolderRecord::Type>(type))));
			child->setIcon(icons.value(type));
			todo << child;
		}
	}
}

// The button shows the order in use
void MainWin::updateOrder()
{
	const bool descending = mDescending->isChecked();

	mOrder->setIcon(Icons::get(descending ? "arrow-down-wide-narrow" : "arrow-up-narrow-wide"));
	mOrder->setText(descending ? tr("Descending") : tr("Ascending"));
}

void MainWin::changeEvent(QEvent *event)
{
	QMainWindow::changeEvent(event);
	// the theme may change while the program runs
	if(event->type() == QEvent::PaletteChange) QTimer::singleShot(0, this, &MainWin::updateIcons);
}

void MainWin::updateActions()
{
	const bool open	  = (mDB != nullptr);
	const bool idle	  = (mJob == nullptr);
	const bool medium = open && (currentMedium() != FolderRecord::TopLevel);
	const bool entry  = open && mList->currentIndex().isValid();
	const bool media  = entry && (mEntries->item(mList->currentIndex().row()).type != FileType::GT_UNKNOWN);

	mNew->setEnabled(idle);
	mOpen->setEnabled(idle);
	mAdd->setEnabled(open && idle);
	mRefresh->setEnabled(medium && idle);
	mRetry->setEnabled(medium && idle);
	mEdit->setEnabled(medium && idle);
	mMediumStatistics->setEnabled(medium);
	mRemove->setEnabled(medium && idle);
	mImport->setEnabled(open && idle);
	mCompact->setEnabled(open && idle);
	mSettings->setEnabled(open && idle);
	mPassword->setEnabled(open && idle && mDB->cipher().isActive());
	mStatistics->setEnabled(open);
	mPreview->setEnabled(entry);
	mOpenOriginal->setEnabled(media);
	mOpenFolder->setEnabled(entry);
}

// Asks for the password if there is one. False without a message: cancelled.
bool MainWin::openCatalogFile(DataBase *db, const QString &title)
{
	bool ok = db->open();

	for(QString problem; !ok && db->needsPassword(); problem = db->errorText()) {
		QString		  text	  = tr("Password for \"%1\":").arg(plain(QFileInfo(db->file()).completeBaseName()));
		bool		  entered = false;
		if(!problem.isEmpty()) text.prepend(problem + "\n\n");
		const QString password = QInputDialog::getText(this, title, text, QLineEdit::Password, QString(), &entered);
		if(!entered) return false;
		if(password.isEmpty()) continue;

		QApplication::setOverrideCursor(Qt::WaitCursor);
		ok = db->open(password);
		QApplication::restoreOverrideCursor();
	}

	return ok;
}

bool MainWin::useCatalog(const QString &fileName, bool create, const QString &password)
{
	const QString title = create ? tr("New catalog") : tr("Open catalog");

	if(create && (mDB != nullptr) && (QFileInfo(fileName) == QFileInfo(mDB->file()))) {
		QMessageBox::critical(this, title, tr("This catalog is open and cannot be overwritten."));
		return false;
	}

	DataBase *db = new DataBase();

	db->setFile(fileName);
	if(!db->init() || !(create ? db->create(password) : openCatalogFile(db, title))) {
		// with a password: the user gave up
		if(!db->needsPassword()) QMessageBox::critical(this, title, tr("%1 cannot be opened.").arg(QDir::toNativeSeparators(fileName)) + "\n\n" + db->errorText());
		delete db;
		return false;
	}

	DataBase *old = mDB;
	mDB = db;
	mDetail->clear();
	mEntries->setDataBase(mDB);
	const QByteArray before = (old != nullptr) ? old->cipher().catalog() : QByteArray();
	delete old;
	if(before != mDB->cipher().catalog()) Cipher::forget(before);
	mFolders->clear();		// its ids mean something else in the new catalog

	const QString name = QFileInfo(fileName).completeBaseName();
	setWindowTitle((mDB->cipher().isActive() ? tr("%1 (encrypted)").arg(name) : name) + " - Thumbarium");
	AppSettings().setValue("lastCatalog", QFileInfo(fileName).absoluteFilePath());
	loadFolders();

	return true;
}

void MainWin::newCatalog()
{
	QFileDialog dialog(this, tr("New catalog"), QFileInfo(AppSettings().value("lastCatalog").toString()).path(), tr("Thumbarium catalog (*.thumbarium)"));

	// with the default suffix the dialog asks before overwriting the real name
	dialog.setAcceptMode(QFileDialog::AcceptSave);
	dialog.setDefaultSuffix("thumbarium");

	if(!dialog.exec() || dialog.selectedFiles().isEmpty()) return;

	PasswordWin protection(PasswordWin::NewCatalog, this);
	if(protection.exec()) useCatalog(dialog.selectedFiles().constFirst(), true, protection.password());
}

void MainWin::openCatalog()
{
	const QString fileName = QFileDialog::getOpenFileName(this, tr("Open catalog"), QFileInfo(AppSettings().value("lastCatalog").toString()).path(), tr("Thumbarium catalog (*.thumbarium)"));

	if(!fileName.isEmpty()) useCatalog(fileName, false);
}

// Fills the tree, keeps selection and open branches
void MainWin::loadFolders()
{
	const DataBase::Id selected = currentFolder();
	QSet<DataBase::Id> expanded;
	QList<QStandardItem *> todo = {mFolders->invisibleRootItem()};
	while(!todo.isEmpty()) {
		QStandardItem *item = todo.takeLast();
		for(int i = 0; i < item->rowCount(); i++) {
			if(mTree->isExpanded(item->child(i)->index())) expanded << item->child(i)->data(IdRole).toLongLong();
			todo << item->child(i);
		}
	}

	const int			 scrolled = mTree->verticalScrollBar()->value();
	const QSignalBlocker block(mTree->selectionModel());
	mFolders->clear();

	QHash<int, QIcon> icons;
	const auto create = [&icons](const QString &name, DataBase::Id id, int type) {
		if(!icons.contains(type)) icons.insert(type, Icons::get(Icons::forFolder(static_cast<FolderRecord::Type>(type))));
		QStandardItem *item = new QStandardItem(icons.value(type), name);
		item->setData(id, IdRole);
		item->setData(type, TypeRole);
		return item;
	};

	QStandardItem *all = create(tr("All media"), FolderRecord::TopLevel, FolderRecord::FR_ROOT);
	mFolders->appendRow(all);

	QHash<DataBase::Id, QStandardItem *>	   items;
	QList<QPair<DataBase::Id, QStandardItem *>> order;
	QSqlQuery query = mDB->newQuery();
	query.exec("SELECT id, parent, name, type FROM Folder ORDER BY name COLLATE NOCASE");
	while(query.next()) {
		QStandardItem *item = create(query.value(2).toString(), query.value(0).toLongLong(), query.value(3).toInt());
		items.insert(query.value(0).toLongLong(), item);
		order.append({query.value(1).toLongLong(), item});
	}
	for(const auto &entry : std::as_const(order)) items.value(entry.first, all)->appendRow(entry.second);

	mTree->expand(all->index());
	for(auto it = items.cbegin(); it != items.cend(); ++it) {
		if(expanded.contains(it.key())) mTree->expand(it.value()->index());
	}
	mTree->setCurrentIndex(items.value(selected, all)->index());
	mTree->verticalScrollBar()->setValue(scrolled);
	mTree->scrollTo(mTree->currentIndex());

	loadFileTypes();
	loadEntries(selected == currentFolder(), true);
}

// The filter offers the file types that are in the catalog, below the fixed ones
void MainWin::loadFileTypes()
{
	const QSignalBlocker block(mType);
	const QString		 chosen = mType->currentData().toString();
	const int			 index	= mType->currentIndex();

	while(mType->count() > FixedFilters) mType->removeItem(FixedFilters);
	const EntryModel::FileTypes types = EntryModel::fileTypes(mDB);
	for(const QStringList &names : {types.media, types.other}) {
		if(!names.isEmpty()) mType->insertSeparator(mType->count());
		for(const QString &name : names) mType->addItem(name, name);
	}
	mType->setCurrentIndex(chosen.isEmpty() ? index : qMax(0, mType->findData(chosen)));
}

DataBase::Id MainWin::currentFolder() const
{
	return mTree->currentIndex().isValid() ? mTree->currentIndex().data(IdRole).toLongLong() : FolderRecord::TopLevel;
}

DataBase::Id MainWin::currentMedium(QString *name) const
{
	QModelIndex index = mTree->currentIndex();

	// below "All media" come the media
	while(index.parent().parent().isValid()) index = index.parent();
	if(!index.parent().isValid()) return FolderRecord::TopLevel;
	if(name != nullptr) *name = index.data().toString();

	return index.data(IdRole).toLongLong();
}

void MainWin::folderChanged()
{
	if(mDB == nullptr) return;

	loadEntries(false, true);
}

// "stay" keeps the selected file and the place in the list
void MainWin::loadEntries(bool stay, bool fresh)
{
	EntryModel::Filter filter;

	filter.text = mSearch->text();
	filter.regex = mRegex->isChecked();
	filter.fileType = mType->currentData().toString();
	if(filter.fileType.isEmpty()) filter.type = static_cast<EntryModel::TypeFilter>(mType->currentIndex());
	if(mUseDate->isChecked()) {
		filter.from = mFrom->date();
		filter.to	= mTo->date();
	}

	const QModelIndex  current	= mList->currentIndex();
	const DataBase::Id selected = (stay && current.isValid()) ? mEntries->item(current.row()).id : 0;
	const int		   scrolled = mList->verticalScrollBar()->value();

	// a search always looks below the chosen folder, too, and so does every filter
	const bool recursive = mRecursive->isChecked() || !filter.text.trimmed().isEmpty() || !filter.fileType.isEmpty() || (mType->currentIndex() > 0);
	if(!mEntries->load(currentFolder(), recursive, filter, fresh)) statusBar()->showMessage(tr("The catalog cannot be read."), 10000);

	if(!stay) mList->scrollToTop();
	else	  restoreEntry(selected, scrolled);
	entryChanged();
}

void MainWin::restoreEntry(DataBase::Id entry, int scrolled)
{
	const int row = (entry == 0) ? -1 : mEntries->rowOf(entry);

	mList->doItemsLayout();
	mList->verticalScrollBar()->setValue(scrolled);
	if(row < 0) return;
	mList->setCurrentIndex(mEntries->index(row));
	mList->scrollTo(mEntries->index(row));
}

void MainWin::filterChanged()
{
	if(mDB != nullptr) loadEntries(true, false);
}

void MainWin::sortingChanged()
{
	updateOrder();

	const QModelIndex  current	= mList->currentIndex();
	const DataBase::Id selected = current.isValid() ? mEntries->item(current.row()).id : 0;

	mEntries->setSorting(static_cast<EntryModel::SortKey>(mSort->currentIndex()), mDescending->isChecked() ? Qt::DescendingOrder : Qt::AscendingOrder);
	restoreEntry(selected, 0);
	entryChanged();
}

void MainWin::updateCount()
{
	const QLocale locale;
	const int	  shown = mEntries->rowCount(), total = mEntries->totalCount();

	mCount->setText((shown == total) ? tr("%n file(s)", nullptr, total) : tr("%1 of %2 files").arg(locale.toString(shown), locale.toString(total)));

	QString hint;
	if(mDB == nullptr) {
		hint = tr("Create a new catalog or open an existing one.");
	} else if(shown == 0) {
		if((mFolders->rowCount() == 0) || (mFolders->item(0)->rowCount() == 0)) hint = tr("The catalog is still empty. \"Add medium\" reads a CD, a disk or a folder.");
		else if(!mEntries->filterError().isEmpty()) hint = tr("This is not a valid regular expression: %1").arg(mEntries->filterError());
		else if(total > 0)					   hint = tr("Nothing found.");
		else if(!mRecursive->isChecked() && mTree->model()->hasChildren(mTree->currentIndex())) hint = tr("There are only subfolders here. \"Include subfolders\" shows their files as well.");
		else								   hint = tr("There are no files here.");
	}
	mHint->setText(hint);
	mHint->setVisible(!hint.isEmpty());
}

void MainWin::entryChanged()
{
	const QModelIndex index = mList->currentIndex();

	if(index.isValid() && (mDB != nullptr)) mDetail->showEntry(mDB, mEntries->item(index.row()));
	else									mDetail->clear();
	updateActions();
	if(mDB == nullptr) updateCount();
}

void MainWin::showPreview()
{
	const QModelIndex index = mList->currentIndex();
	if(!index.isValid()) return;

	bool	   chosen = false;
	PreviewWin preview(mDB, mEntries, index.row(), [this, &chosen](DataBase::Id entry, qint64 ms) { return chooseThumb(entry, ms) && (chosen = true); }, this);
	preview.exec();
	const int row = mEntries->rowOf(preview.entry());
	if(row >= 0) mList->setCurrentIndex(mEntries->index(row));
	if(chosen) entryChanged();
}

// A picture of a film becomes its thumbnail
bool MainWin::chooseThumb(DataBase::Id entry, qint64 ms)
{
	// both writing to the catalog would make the window wait
	if(mJob != nullptr) {
		QMessageBox::information(this, tr("Use as thumbnail"), tr("Please wait until \"%1\" is finished.").arg(mJob->title()));
		return false;
	}
	if(!ThumbnailRecord::chooseFrame(mDB, entry, ms)) {
		QMessageBox::critical(this, tr("Use as thumbnail"), tr("The catalog cannot be written."));
		return false;
	}
	mEntries->thumbChanged(entry);

	return true;
}

void MainWin::showStatistics()
{
	if(mDB == nullptr) return;

	QApplication::setOverrideCursor(Qt::WaitCursor);
	StatisticsWin dialog(mDB, FolderRecord::TopLevel, this);
	QApplication::restoreOverrideCursor();
	dialog.exec();
}

void MainWin::showMediumStatistics()
{
	const DataBase::Id medium = currentMedium();
	if((mDB == nullptr) || (medium == FolderRecord::TopLevel)) return;

	QApplication::setOverrideCursor(Qt::WaitCursor);
	StatisticsWin dialog(mDB, medium, this);
	QApplication::restoreOverrideCursor();
	dialog.exec();
}

void MainWin::editTagColors()
{
	QList<Tag>	 used;
	QSet<QString> seen;

	for(int row = 0; row < mEntries->rowCount(); row++) {
		const QList<Tag> tags = Tags::of(mEntries->item(row));
		for(const Tag &tag : tags) {
			const QString name = QString::number(tag.group) + tag.text;
			if(seen.contains(name)) continue;
			seen.insert(name);
			used << tag;
		}
	}

	TagColorsWin dialog(used, this);
	connect(&dialog, &TagColorsWin::changed, mList->viewport(), qOverload<>(&QWidget::update));
	dialog.exec();
}

// Full path of the original; explains what is missing if there is none
QString MainWin::originalPath(const EntryModel::Item &item, bool folderOnly)
{
	QStringList	 path;
	FolderRecord folder(mDB);
	DataBase::Id id = item.folder;

	if(!folderOnly) path << item.name;
	while(folder.load(id) && (folder.getParent() != FolderRecord::TopLevel)) {
		path.prepend(folder.getName());
		id = folder.getParent();
	}

	MediumRecord medium;
	if(!medium.load(mDB, id)) {
		// e.g. imported from CdCat
		QMessageBox::information(this, tr("Open original"), tr("The catalog does not know yet where \"%1\" is. Please use \"Refresh medium\" once and choose its folder.").arg(plain(folder.getName())));
		return QString();
	}
	QApplication::setOverrideCursor(Qt::WaitCursor);
	const QList<MediumRecord::Place> places = medium.locate(true);
	QApplication::restoreOverrideCursor();
	if(places.isEmpty()) {
		QString text = tr("Please connect the medium \"%1\".").arg(plain(folder.getName()));
		if(!medium.label.isEmpty()) text += "\n\n" + tr("Volume name: %1").arg(plain(medium.label));
		QMessageBox::information(this, tr("Open original"), text);
		return QString();
	}

	QString full, other;
	for(const MediumRecord::Place &place : places) {
		full = path.isEmpty() ? place.path : QDir(place.path).filePath(path.join('/'));
		const QFileInfo info(full);
		// another volume may have a file of this name, too
		const bool certain = (places.size() == 1) && ((place.match == MediumRecord::Same) || folderOnly);
		if(info.exists() && (certain || (!folderOnly && (info.size() == item.size)))) return full;
		if(info.exists()) other = full;
	}
	if(!other.isEmpty()) {
		QMessageBox::information(this, tr("Open original"), tr("It is not certain that %1 belongs to the medium \"%2\". \"Refresh medium\" checks it.").arg(plain(QDir::toNativeSeparators(other)), plain(folder.getName())));
		return QString();
	}
	QMessageBox::information(this, tr("Open original"), tr("%1 no longer exists. \"Refresh medium\" brings the catalog up to date.").arg(plain(QDir::toNativeSeparators(full))));
	return QString();
}

void MainWin::openOriginal()
{
	const QModelIndex index = mList->currentIndex();

	// only media files: opening an unknown file could start a program
	if(!index.isValid() || (mEntries->item(index.row()).type == FileType::GT_UNKNOWN)) return;

	const QString path = originalPath(mEntries->item(index.row()), false);
	if(!path.isEmpty() && !QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
		QMessageBox::warning(this, tr("Open original"), tr("The system has no program to open %1.").arg(plain(QDir::toNativeSeparators(path))));
	}
}

void MainWin::openFolder()
{
	const QModelIndex index = mList->currentIndex();
	if(!index.isValid()) return;

	const QString path = originalPath(mEntries->item(index.row()), true);
	if(!path.isEmpty() && !QDesktopServices::openUrl(QUrl::fromLocalFile(path))) {
		QMessageBox::warning(this, tr("Open original"), tr("The system has no program to open %1.").arg(plain(QDir::toNativeSeparators(path))));
	}
}

// Runs one job at a time; "finished" is called after success or cancelling
bool MainWin::startJob(Job *job, const std::function<void()> &finished)
{
	if(mJob != nullptr) {
		delete job;
		return false;
	}

	mJob		 = job;
	mJobFinished = finished;
	mProgress	 = new ProgressWin(job, this);
	connect(job, &QThread::finished, this, &MainWin::jobFinished);
	updateActions();
	mProgress->show();
	job->start();

	return true;
}

void MainWin::jobFinished()
{
	Job *job = mJob;

	mJob = nullptr;
	mProgress->deleteLater();
	mProgress = nullptr;

	loadFolders();
	updateActions();

	if(mCloseAfterJob) {
		job->deleteLater();
		close();
		return;
	}
	if(job->result() == Job::Failed) {
		QMessageBox::critical(this, job->title(), job->errorText());
	} else if(mJobFinished) {
		mJobFinished();
	}
	job->deleteLater();
}

void MainWin::closeEvent(QCloseEvent *event)
{
	if((mJob != nullptr) && !mCloseAfterJob
	   && (QMessageBox::question(this, mJob->title(), tr("This is still running. Cancel it and quit?")) != QMessageBox::Yes)) {
		event->ignore();
		return;
	}
	// it may have finished while the question was open
	if(mJob != nullptr) {
		event->ignore();
		mCloseAfterJob = true;
		mProgress->cancelJob();		// closes when it is done
		return;
	}

	AppSettings settings;
	settings.setValue("geometry", saveGeometry());
	settings.setValue("splitter", mSplitter->saveState());
	settings.setValue("thumbSize", mSize->value());
	settings.setValue("sort", mSort->currentIndex());
	settings.setValue("descending", mDescending->isChecked());
	settings.setValue("showTags", mShowTags->isChecked());
	settings.setValue("enlargePreview", mEnlarge->isChecked());
	event->accept();
}

void MainWin::addMedium()
{
	ScanWin dialog(mDB, this);
	if(!dialog.exec()) return;

	ScanJob *job = new ScanJob(mDB->file(), dialog.path(), dialog.name(), dialog.type());
	startJob(job, [this, job] {
		if(job->result() == Job::Cancelled) {
			if(job->medium() != 0) statusBar()->showMessage(tr("Cancelled. \"Refresh medium\" continues where it stopped."), 10000);
			return;
		}
		QString		text  = tr("The medium has been read.");
		const auto &summary = job->summary();
		if(job->failedFiles() > 0) text += "\n\n" + tr("%n file(s) could not be read. The filter \"Unreadable files\" shows them.", nullptr, job->failedFiles());
		if(!summary.unreadable.isEmpty()) text += "\n\n" + tr("Folders without access:") + "\n" + summary.unreadable.mid(0, 10).join('\n');
		if((job->failedFiles() > 0) || !summary.unreadable.isEmpty()) QMessageBox::warning(this, job->title(), text);
		else statusBar()->showMessage(text, 10000);
	});
}

// Runs in the main thread while the job waits for the answer
ScanJob::Decision MainWin::confirmRefresh(const QString &name, const ScanJob::Summary &summary)
{
	if(mCloseAfterJob) return ScanJob::Cancel;

	if(summary.doubtful) {
		const QLocale locale;
		QMessageBox	  box(QMessageBox::Warning, tr("Refresh medium"), ((summary.recognized * 2LL < summary.known) ? tr("This is probably not the medium \"%1\".") : tr("Is this really the medium \"%1\"?")).arg(plain(name)), QMessageBox::Cancel, this);
		box.setInformativeText(tr("Of its %1 files in the catalog, %2 are here unchanged. %3 are different, %4 are missing, %5 are new. Nothing has been changed yet.")
								   .arg(locale.toString(summary.known), locale.toString(summary.recognized), locale.toString(summary.changed), locale.toString(summary.missing), locale.toString(summary.added)));
		QPushButton *choose = box.addButton(tr("Choose folder ..."), QMessageBox::ActionRole);
		QPushButton *proceed = box.addButton(tr("Refresh all the same"), QMessageBox::DestructiveRole);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		mChooseFolder = (box.clickedButton() == choose);
		if((box.clickedButton() != proceed) || mCloseAfterJob) return ScanJob::Cancel;
	}

	QStringList lines = {tr("New files: %1").arg(summary.added), tr("Changed files: %1").arg(summary.changed), tr("Missing files: %1").arg(summary.missing)};
	if(summary.unfinished > 0) lines << tr("Not read yet: %1").arg(summary.unfinished);
	if(!summary.unreadable.isEmpty()) lines << tr("Folders without access (stay as they are): %1").arg(summary.unreadable.size());

	if((summary.missing == 0) && summary.unreadable.isEmpty()) return ScanJob::KeepMissing;		// nothing to decide

	QMessageBox box(QMessageBox::Question, tr("Refresh medium"), lines.join('\n'), QMessageBox::NoButton, this);
	if(summary.missing > 0) box.setInformativeText(tr("Remove the missing files from the catalog? Their previews are lost then."));
	QPushButton *remove = (summary.missing > 0) ? box.addButton(tr("Remove missing"), QMessageBox::DestructiveRole) : nullptr;
	QPushButton *keep	= box.addButton((summary.missing > 0) ? tr("Keep missing") : tr("Continue"), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(keep);
	if(!summary.unreadable.isEmpty()) box.setDetailedText(summary.unreadable.join('\n'));
	box.exec();

	if((remove != nullptr) && (box.clickedButton() == remove)) return ScanJob::RemoveMissing;
	return (box.clickedButton() == keep) ? ScanJob::KeepMissing : ScanJob::Cancel;
}

void MainWin::refreshMedium()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	refresh(medium, name, false);
}

void MainWin::retryFailed()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	refresh(medium, name, true);
}

// The medium is given: the selection may be another one by the time it asks again
void MainWin::refresh(DataBase::Id medium, const QString &name, bool retryFailed, bool chooseFolder)
{
	MediumRecord record;
	QString		 path;
	bool		 anyVolume = false;
	bool		 several   = false;

	if(medium == FolderRecord::TopLevel) return;

	mChooseFolder = false;
	if(!chooseFolder && record.load(mDB, medium)) {
		QApplication::setOverrideCursor(Qt::WaitCursor);
		const QList<MediumRecord::Place> places = record.locate();
		QApplication::restoreOverrideCursor();
		several = (places.size() > 1);
		if(places.size() == 1) path = places.constFirst().path;
	}

	if(path.isEmpty()) {
		QMessageBox box(QMessageBox::Question, tr("Refresh medium"), (several ? tr("Several connected drives could be the medium \"%1\".") : tr("The medium \"%1\" is not connected.")).arg(plain(name)), QMessageBox::Cancel, this);
		box.setInformativeText(several ? tr("Please choose its folder, or disconnect the others and try again.")
									   : tr("Please connect it and try again. If the files have moved, or if this computer does not recognize the medium, choose its folder."));
		QPushButton *retry	= box.addButton(tr("Try again"), QMessageBox::AcceptRole);
		QPushButton *choose = box.addButton(tr("Choose folder ..."), QMessageBox::ActionRole);
		if(!chooseFolder) box.exec();
		if(!chooseFolder && (box.clickedButton() == retry)) {
			QTimer::singleShot(0, this, [this, medium, name, retryFailed] { refresh(medium, name, retryFailed); });
			return;
		}
		if(!chooseFolder && (box.clickedButton() != choose)) return;

		path = QFileDialog::getExistingDirectory(this, tr("New place of \"%1\"").arg(name));
		if(path.isEmpty()) return;
		anyVolume = true;
	}

	const auto cancelled = std::make_shared<const Job *>(nullptr);		// the job below
	const ScanJob::ConfirmFunction confirm = [this, cancelled, name](const ScanJob::Summary &summary) {
		// Not a blocking connection: if the window goes away, nobody answers
		struct Answer {
			QSemaphore		  ready;
			ScanJob::Decision decision = ScanJob::Cancel;
		};
		const auto answer = std::make_shared<Answer>();
		QMetaObject::invokeMethod(this, [this, summary, answer, name] {
			answer->decision = confirmRefresh(name, summary);
			answer->ready.release();
		}, Qt::QueuedConnection);
		while(!answer->ready.tryAcquire(1, 100)) {
			if(*cancelled && (*cancelled)->isCancelled()) return ScanJob::Cancel;
		}
		return answer->decision;
	};
	ScanJob *job = new ScanJob(mDB->file(), path, medium, confirm);
	*cancelled = job;
	job->setAnyVolume(anyVolume);
	job->setRetryFailed(retryFailed);
	startJob(job, [this, job, medium, name, retryFailed] {
		const auto &summary = job->summary();
		if(mChooseFolder && !mCloseAfterJob) QTimer::singleShot(0, this, [this, medium, name, retryFailed] { refresh(medium, name, retryFailed, true); });
		if(job->result() == Job::Cancelled) statusBar()->showMessage(tr("Cancelled. \"Refresh medium\" continues where it stopped."), 10000);
		else statusBar()->showMessage(tr("Refreshed: %1 new, %2 changed, %3 missing, %4 unreadable").arg(summary.added).arg(summary.changed).arg(summary.missing).arg(job->failedFiles()), 15000);
	});
}

void MainWin::editMedium()
{
	const DataBase::Id medium = currentMedium();
	if(medium == FolderRecord::TopLevel) return;

	if(MediumWin(mDB, medium, this).exec()) loadFolders();
}

void MainWin::removeMedium()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	if(medium == FolderRecord::TopLevel) return;

	QMessageBox box(QMessageBox::Warning, tr("Remove medium"), tr("Remove \"%1\" and all its previews from the catalog?").arg(plain(name)), QMessageBox::Cancel, this);
	box.setInformativeText(tr("The files on the medium itself are not touched."));
	QPushButton *remove = box.addButton(tr("Remove"), QMessageBox::DestructiveRole);
	box.setDefaultButton(QMessageBox::Cancel);
	box.exec();

	if(box.clickedButton() != remove) return;

	RemoveJob *job = new RemoveJob(mDB->file(), medium);
	connect(job, &RemoveJob::removed, this, &MainWin::loadFolders);
	startJob(job);
}

void MainWin::importCdCat()
{
	const QString fileName = QFileDialog::getOpenFileName(this, tr("Import CdCat catalog"), QString(), tr("CdCat export (*.xml)"));

	if(!fileName.isEmpty()) startJob(new CdCatImporter(mDB->file(), fileName));
}

void MainWin::compactCatalog()
{
	startJob(new CompactJob(mDB->file()));
}

void MainWin::editSettings()
{
	SettingsWin(mDB->getSettings(), this).exec();
}

void MainWin::changePassword()
{
	PasswordWin dialog(PasswordWin::Change, this);
	if(!dialog.exec()) return;

	QApplication::setOverrideCursor(Qt::WaitCursor);
	const Cipher::Result result = mDB->changePassword(dialog.oldPassword(), dialog.password());
	QApplication::restoreOverrideCursor();
	if(result == Cipher::Ready)				 statusBar()->showMessage(tr("The password has been changed."), 10000);
	else if(result == Cipher::PasswordWrong) QMessageBox::warning(this, dialog.windowTitle(), tr("The old password is wrong."));
	else									 QMessageBox::critical(this, dialog.windowTitle(), tr("The catalog cannot be written."));
}

void MainWin::about()
{
	QMessageBox		box(this);
	const QDateTime built = QDateTime::fromString(qApp->property("buildTime").toString(), Qt::ISODate).toLocalTime();

	box.setWindowTitle(tr("About Thumbarium"));
	box.setIconPixmap(Icons::pixmap("thumbarium", 64, palette().color(QPalette::WindowText), devicePixelRatioF()));
	box.setTextFormat(Qt::RichText);
	box.setText(QString("<h3>Thumbarium %1 %2</h3>").arg(THUMBARIUM_VERSION, THUMBARIUM_STAGE)
				+ (built.isValid() ? "<p>" + tr("Compiled on %1").arg(QLocale().toString(built, QLocale::ShortFormat)) + "</p>" : QString())
				+ "<p><b>" + tr("Alpha version: for trying out, not for the only copy of anything.") + "</b></p>"
				+ tr("<p>Offline media catalogue.</p>"
					 "<p>Copyright (C) 2015-2026 Ronny Krueger</p>"
					 "<p>Free software under the GNU General Public License, version 3 or later, without any warranty.</p>"
					 "<p>Uses Qt %1, FFmpeg (LGPL), dav1d (BSD), LibRaw (LGPL), Exiv2 (GPL), MuPDF (AGPL), Monocypher (BSD) and icons by Lucide (ISC).</p>").arg(qVersion()));
	box.addButton(QMessageBox::Close);
	QPushButton *qt = box.addButton(tr("About Qt"), QMessageBox::HelpRole);
	box.exec();
	if(box.clickedButton() == qt) QApplication::aboutQt();
}
