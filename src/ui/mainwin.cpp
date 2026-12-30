// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mainwin.h"

#include "appearance.h"
#include "appsettings.h"
#include "background.h"
#include "catalogjobs.h"
#include "cdcatimporter.h"
#include "drive.h"
#include "drivebox.h"
#include "entrydetail.h"
#include "duplicateswin.h"
#include "exportwin.h"
#include "filmrecord.h"
#include "folderlisting.h"
#include "frameswin.h"
#include "icons.h"
#include "mediumwin.h"
#include "metawin.h"
#include "passwordwin.h"
#include "plaintext.h"
#include "originalfile.h"
#include "namingwin.h"
#include "previewwin.h"
#include "jobswin.h"
#include "scanqueue.h"
#include "scanreport.h"
#include "scanwin.h"
#include "sealedtext.h"
#include "settingswin.h"
#include "statisticswin.h"
#include "tagcolorswin.h"
#include "thumbnailrecord.h"
#include "unreadablewin.h"

#include <QActionGroup>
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
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QStyledItemDelegate>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QScrollBar>
#include <QSemaphore>
#include <QSlider>
#include <QSqlError>
#include <QSplitter>
#include <QStatusBar>
#include <QTime>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <memory>

static const int LiveInterval = 2000;		// ms

static const int FixedFilters = EntryModel::DuplicatePhotos + 1;		// file types follow in the list

static const int LayoutBatch = 1000;		// files

MainWin::MainWin(QWidget *parent) : QMainWindow(parent)
{
	setWindowTitle("Thumbarium");
	resize(1360, 820);

	mQueue	= new ScanQueue(this);
	mLookAgain = new QTimer(this);
	mLookAgain->setSingleShot(true);
	connect(mLookAgain, &QTimer::timeout, this, &MainWin::startNext);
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
	mTogether->setChecked(settings.value("keepTogether", true).toBool());
	mEnlarge->setChecked(settings.value("enlargePreview", true).toBool());
}

// While this exists nothing from the queue starts
class MainWin::Hold
{
	public:
		explicit Hold(MainWin *win) : mWin(win) { mWin->mHolds++; }
		~Hold()
		{
			mWin->mHolds--;
			QTimer::singleShot(0, mWin, &MainWin::startNext);
		}

		Hold(const Hold &) = delete;
		Hold &operator=(const Hold &) = delete;

	private:
		MainWin *mWin;
};

MainWin::~MainWin()
{
	mRenaming.reset();
	const QList<Active> active = std::exchange(mActive, {});
	for(const Active &one : active) one.job->cancel();
	for(const Active &one : active) delete one.job;		// waits
	mEntries->setReaders(nullptr, nullptr, nullptr);
	mReaders.reset();
	if(mDB != nullptr) mDB->forgetPassword();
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
	mClose	  = action(tr("C&lose catalog"), QKeySequence("Ctrl+Shift+W"), &MainWin::closeCatalog);
	mClose->setObjectName("closeCatalog");
	mAdd	  = action(tr("&Add medium ..."), QKeySequence("Ctrl+Shift+N"), &MainWin::addMedium);
	mRefresh  = action(tr("&Refresh medium"), QKeySequence("F5"), &MainWin::refreshMedium);
	mRefresh->setObjectName("refresh");
	mRefreshFolder = action(tr("Refres&h only this folder"), QKeySequence("Ctrl+F5"), &MainWin::refreshFolder);
	mRefreshFolder->setObjectName("refreshFolder");
	mRefreshFolder->setToolTip(tr("With all folders below. The rest of the medium is not looked at."));
	mRefreshSelected = action(tr("Refresh only the selec&tion"), QKeySequence("Shift+F5"), &MainWin::refreshSelected);
	mRefreshSelected->setObjectName("refreshSelected");
	mRefreshSelected->setToolTip(tr("Selected files are read again even if they have not changed, folders with all that is in them are compared."));
	mRetry	  = action(tr("Read &unreadable files again"), QKeySequence(), &MainWin::retryFailed);
	mShowFailed = action(tr("Sho&w unreadable files ..."), QKeySequence(), &MainWin::showMediumUnreadable);
	mShowFailed->setObjectName("showUnreadable");
	mEdit	  = action(tr("Re&name medium or change its type ..."), QKeySequence("F2"), &MainWin::editMedium);
	mEdit->setObjectName("editMedium");
	mRenameFolder = action(tr("Rename folder in the catalog ..."), QKeySequence(), &MainWin::renameFolder);
	mRenameFolder->setObjectName("renameFolder");
	mMediumStatistics = action(tr("&Statistics of this medium ..."), QKeySequence("Ctrl+Shift+I"), &MainWin::showMediumStatistics);
	mJobs	  = action(tr("&Jobs ..."), QKeySequence("Ctrl+J"), &MainWin::showJobs);
	mJobs->setObjectName("showJobs");
	mRemove	  = action(tr("Remove &medium ..."), QKeySequence(), &MainWin::removeMedium);
	mImport	  = action(tr("&Import CdCat catalog ..."), QKeySequence(), &MainWin::importCdCat);
	mCompact  = action(tr("&Compact catalog"), QKeySequence(), &MainWin::compactCatalog);
	mSettings = action(tr("&Settings of this catalog ..."), QKeySequence(), &MainWin::editSettings);
	mSettings->setObjectName("catalogSettings");
	mPassword = action(tr("Change pass&word ..."), QKeySequence(), &MainWin::changePassword);
	mPassword->setMenuRole(QAction::NoRole);
	mEncrypt  = action(tr("Encr&ypt catalog ..."), QKeySequence(), &MainWin::encryptCatalog);
	mEncrypt->setObjectName("encryptCatalog");
	mPassword->setObjectName("changePassword");
	mQuit	  = action(tr("&Quit"), QKeySequence::Quit, &MainWin::close);
	mAbout	  = action(tr("&About Thumbarium"), QKeySequence(), &MainWin::about);
	mQuit->setMenuRole(QAction::QuitRole);
	mAbout->setMenuRole(QAction::AboutRole);
	mSettings->setMenuRole(QAction::NoRole);

	mPreview	  = action(tr("&Preview"), QKeySequence("Ctrl+P"), &MainWin::showPreview);
	mOpenOriginal = action(tr("Open or&iginal"), QKeySequence("Ctrl+Return"), &MainWin::openOriginal);
	mOpenFolder	  = action(tr("Open folde&r"), QKeySequence(), &MainWin::openFolder);

	mDetails	  = action(tr("&Edit details ..."), QKeySequence("Ctrl+E"), &MainWin::editDetails);
	mFrames		  = action(tr("Pictures of the fi&lm ..."), QKeySequence("Ctrl+B"), &MainWin::editFrames);

	// Off after every start: this must never happen by accident
	mEditMode = new QAction(tr("Change &originals (edit mode)"), this);
	mEditMode->setObjectName("editMode");
	mEditMode->setCheckable(true);
	connect(mEditMode, &QAction::toggled, this, &MainWin::setEditMode);
	mRenameOriginal	 = action(tr("Rename or&iginal ..."), QKeySequence(), &MainWin::renameOriginal);
	mCopyOriginals	 = action(tr("&Copy originals ..."), QKeySequence(), &MainWin::copyOriginals);
	mDeleteOriginals = action(tr("De&lete originals ..."), QKeySequence(), &MainWin::deleteOriginals);
	for(QAction *change : {mRenameOriginal, mCopyOriginals, mDeleteOriginals}) {
		change->setVisible(false);
		change->setEnabled(false);
		change->setMenuRole(QAction::NoRole);
	}
	mRenameOriginal->setObjectName("renameOriginal");
	mCopyOriginals->setObjectName("copyOriginals");
	mDeleteOriginals->setObjectName("deleteOriginals");
	mSelectSurplus = new QAction(tr("Select all copies but the &best"), this);
	mSelectSurplus->setObjectName("selectSurplus");
	mSelectSurplus->setToolTip(tr("Of the selected films, or of all if none is selected. What may be another film or version, has a better picture or was not read yet is left out."));
	connect(mSelectSurplus, &QAction::triggered, this, &MainWin::selectSurplus);
	mApart = new QAction(tr("No &duplicate"), this);
	mApart->setObjectName("apart");
	mApart->setToolTip(tr("The selected files are other films than the rest of their group. If the whole group is selected, all of them are different."));
	connect(mApart, &QAction::triggered, this, [this] { markApart(true); });
	mTogetherAgain = new QAction(tr("A duplicate a&fter all"), this);
	mTogetherAgain->setObjectName("togetherAgain");
	connect(mTogetherAgain, &QAction::triggered, this, [this] { markApart(false); });

	mUp = action(tr("One folder &up"), QKeySequence("Alt+Up"), &MainWin::goUp);
	mDescending = new QAction(tr("&Descending"), this);
	mDescending->setCheckable(true);
	connect(mDescending, &QAction::toggled, this, &MainWin::sortingChanged);

	mTogether = new QAction(tr("&Keep duplicate films together"), this);
	mTogether->setObjectName("keepTogether");
	mTogether->setCheckable(true);
	mTogether->setChecked(true);
	connect(mTogether, &QAction::toggled, this, [this](bool together) { sortNow([this, together] { mEntries->setTogether(together); }); });

	mShowTags = new QAction(tr("Show &tags"), this);
	mShowTags->setCheckable(true);
	mShowTags->setChecked(true);
	connect(mShowTags, &QAction::toggled, this, [this](bool show) { mDelegate->setShowTags(show); setThumbSize(mSize->value()); });
	mEnlarge = new QAction(tr("Preview in full &width"), this);
	mEnlarge->setCheckable(true);
	mEnlarge->setChecked(true);
	connect(mEnlarge, &QAction::toggled, this, [this](bool enlarge) { mDetail->preview()->setEnlarge(enlarge); });
	mTagColors = action(tr("&Colours of the tags ..."), QKeySequence(), &MainWin::editTagColors);
	mTagColors->setMenuRole(QAction::NoRole);

	mStatistics = action(tr("S&tatistics ..."), QKeySequence("Ctrl+I"), &MainWin::showStatistics);
	mExport = action(tr("&Export as web pages ..."), QKeySequence("Ctrl+Shift+E"), &MainWin::exportPages);

	QMenu *catalog = menuBar()->addMenu(tr("&Catalog"));
	catalog->addActions({mNew, mOpen, mClose});
	QMenu		 *start	 = catalog->addMenu(tr("When the &program starts"));
	QActionGroup *starts = new QActionGroup(this);
	start->setObjectName("start");
	for(const auto &[value, text] : {std::make_pair(LastCatalog, tr("Open the &last catalog")), std::make_pair(FixedCatalog, QString()), std::make_pair(NoCatalog, tr("Open &no catalog"))}) {
		QAction *choice = start->addAction(text);
		choice->setCheckable(true);
		choice->setData(value);
		starts->addAction(choice);
		connect(choice, &QAction::triggered, this, [this, value = value] { chooseStart(value); });
	}
	connect(start, &QMenu::aboutToShow, this, &MainWin::updateStart);
	mStart = start;
	updateStart();
	catalog->addSeparator();
	catalog->addActions({mStatistics, mExport, mImport, mCompact, mSettings, mPassword, mEncrypt});
	catalog->addSeparator();
	catalog->addAction(mQuit);
	QMenu *mediumMenu = menuBar()->addMenu(tr("&Medium"));
	mediumMenu->addActions({mAdd, mRefresh, mRefreshFolder, mRefreshSelected, mShowFailed, mRetry, mJobs, mEdit, mMediumStatistics, mRemove});
	mediumMenu->addSeparator();
	mediumMenu->addActions({mEditMode, mSelectSurplus, mApart, mTogetherAgain, mRenameOriginal, mCopyOriginals, mDeleteOriginals});
	mediumMenu->setToolTipsVisible(true);
	QMenu *view = menuBar()->addMenu(tr("&View"));
	QAction *duplicates = new QAction(tr("&Find duplicate films"), this);
	mChooseFolders = new QAction(tr("F&olders for duplicates ..."), this);
	mChooseFolders->setObjectName("chooseDuplicates");
	connect(mChooseFolders, &QAction::triggered, this, &MainWin::chooseDuplicates);
	connect(duplicates, &QAction::triggered, this, [this] { mType->setCurrentIndex(EntryModel::DuplicateFilms); });
	QList<QAction *> finders;
	for(const auto &[text, name, type] : {std::tuple(tr("Find duplicate &series"), "duplicateSeries", EntryModel::DuplicateSeries), {tr("Find duplicate al&bums"), "duplicateAlbums", EntryModel::DuplicateAlbums}, {tr("Find duplicate p&hotos"), "duplicatePhotos", EntryModel::DuplicatePhotos}}) {
		QAction *action = new QAction(text, this);
		action->setObjectName(name);
		connect(action, &QAction::triggered, this, [this, type = type] { mType->setCurrentIndex(type); });
		finders << action;
	}
	view->addActions({mUp, mDescending, mTogether, duplicates});
	view->addActions(finders);
	mNaming = new QAction(tr("&Names of films ..."), this);
	mNaming->setObjectName("naming");
	connect(mNaming, &QAction::triggered, this, &MainWin::nameFilms);
	view->addActions({mChooseFolders, mNaming});
	view->addSeparator();
	view->addActions({mShowTags, mTagColors, mEnlarge});
	QMenu		 *sound	 = view->addMenu(tr("Sound of films in the ta&gs"));
	QActionGroup *tracks = new QActionGroup(this);
	sound->setObjectName("audioLanguage");
	const auto addTrack = [this, sound, tracks](const QString &text, const QString &code) {
		QAction *track = sound->addAction(text);
		track->setCheckable(true);
		track->setChecked(Tags::audioLanguage() == code);
		track->setData(code);
		tracks->addAction(track);
		connect(track, &QAction::triggered, this, [this, code] {
			Tags::setAudioLanguage(code);
			if(mSort->currentIndex() == EntryModel::SortAudio) sortingChanged();
			mList->viewport()->update();
		});
	};
	addTrack(tr("Always the first audio track"), QString());
	sound->addSection(tr("This language, or else the first track"));
	for(const Tags::Language &language : Tags::languages()) addTrack(language.name, language.code);
	QMenu		 *maps	 = view->addMenu(tr("&Map for positions of photos"));
	QActionGroup *choice = new QActionGroup(this);
	maps->setObjectName("maps");
	for(const auto &[service, text] : {std::make_pair(MapLink::Google, QString("Google Maps")), std::make_pair(MapLink::OpenStreetMap, QString("OpenStreetMap")), std::make_pair(MapLink::None, tr("No link"))}) {
		QAction *map = maps->addAction(text);
		map->setCheckable(true);
		map->setChecked(MapLink::service() == service);
		choice->addAction(map);
		connect(map, &QAction::triggered, this, [this, service = service] {
			MapLink::setService(service);
			entryChanged();
		});
	}
	QMenu		 *looks	  = view->addMenu(tr("&Appearance"));
	QActionGroup *schemes = new QActionGroup(this);
	looks->setObjectName("appearance");
	for(const auto &[scheme, text] : {std::make_pair(Appearance::System, tr("Like the &system")), std::make_pair(Appearance::Light, tr("&Light")), std::make_pair(Appearance::Dark, tr("&Dark"))}) {
		QAction *look = looks->addAction(text);
		look->setCheckable(true);
		look->setChecked(Appearance::scheme() == scheme);
		schemes->addAction(look);
		connect(look, &QAction::triggered, this, [scheme = scheme] { Appearance::setScheme(scheme); });
	}
	view->addSeparator();
	view->addActions({mPreview, mDetails, mFrames, mOpenOriginal, mOpenFolder});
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
	bar->addAction(mUp);
	setContextMenuPolicy(Qt::NoContextMenu);
}

namespace {
// Behind the name of a folder: what a search has found in it. The name itself stays
// as it is, others ask the model for it.
class FolderDelegate final : public QStyledItemDelegate
{
	public:
		using QStyledItemDelegate::QStyledItemDelegate;

	protected:
		void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
		{
			QStyledItemDelegate::initStyleOption(option, index);
			const QVariant hits = index.data(FolderModel::HitsRole);
			if(hits.isValid()) option->text += " [" + QLocale().toString(hits.toLongLong()) + "]";
		}
};
}

void MainWin::createWidgets()
{
	mFolders  = new FolderModel(this);
	mEntries  = new EntryModel(this);
	mDelegate = new EntryDelegate(this);

	mTree = new QTreeView;
	mTree->setModel(mFolders);
	mTree->setItemDelegate(new FolderDelegate(mTree));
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
	mTree->addActions({mRefresh, mRefreshFolder, mShowFailed, mRetry, mEdit, mRenameFolder, mMediumStatistics, mRemove});
	connect(mTree->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWin::folderChanged);
	connect(mTree, &QTreeView::expanded, this, [this](const QModelIndex &index) { mExpanded << index.data(FolderModel::IdRole).toLongLong(); });
	connect(mTree, &QTreeView::collapsed, this, [this](const QModelIndex &index) { mExpanded.remove(index.data(FolderModel::IdRole).toLongLong()); });

	mList = new QListView;
	mList->setModel(mEntries);
	mList->setObjectName("files");
	mList->setItemDelegate(mDelegate);
	mList->setViewMode(QListView::IconMode);
	mList->setMovement(QListView::Static);
	mList->setResizeMode(QListView::Adjust);
	mList->setUniformItemSizes(true);
	mList->setLayoutMode(QListView::Batched);
	mList->setBatchSize(LayoutBatch);
	mList->setMouseTracking(true);
	mList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	mList->setContextMenuPolicy(Qt::ActionsContextMenu);
	mList->addActions({mPreview, mDetails, mFrames, mOpenOriginal, mOpenFolder, mRefreshSelected, mSelectSurplus, mApart, mTogetherAgain, mRenameOriginal, mCopyOriginals, mDeleteOriginals});
	mList->setSelectionMode(QAbstractItemView::ExtendedSelection);
	connect(mList->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWin::updateCount);
	connect(mList->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWin::updateActions);
	connect(mList->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { mKeepChanged = true; });
	connect(mList->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWin::entryChanged);
	// after the view did its part
	connect(mEntries, &QAbstractItemModel::modelAboutToBeReset, this, &MainWin::keepPlace);
	connect(mEntries, &QAbstractItemModel::modelReset, this, &MainWin::restorePlace);
	// it lays out everything anew and must get at least as far as it is scrolled
	connect(mEntries, &QAbstractItemModel::rowsAboutToBeInserted, this, [this] { mList->setBatchSize(qMax(LayoutBatch, firstVisible() + LayoutBatch)); });
	connect(mEntries, &EntryModel::stateChanged, this, &MainWin::updateCount);
	connect(mEntries, &EntryModel::loaded, this, &MainWin::listLoaded);
	connect(mEntries, &EntryModel::hitsChanged, this, [this] { mFolders->setHits(mEntries->hits()); });
	connect(mEntries, &EntryModel::failed, this, &MainWin::unreachable);
	connect(mEntries, &EntryModel::itemRefreshed, this, [this](DataBase::Id file) { if(file == mDetail->entry()) entryChanged(); });
	connect(mList, &QListView::activated, this, &MainWin::activate);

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
	mSearch->setPlaceholderText(tr("Search in names, titles, artists and albums"));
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
	mType->addItems({tr("All files"), tr("Photos and films"), tr("Photos"), tr("Films"), tr("Music"), tr("Documents"), tr("Comics"), tr("Archives"), tr("Fonts"), tr("Unreadable files"), tr("Duplicate films"), tr("Duplicate series"), tr("Duplicate albums"), tr("Duplicate photos")});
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
	mSort->addItems({tr("By name"), tr("By date"), tr("By size"), tr("By type"), tr("By length"), tr("By resolution"), tr("By sound"), tr("By codec")});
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
	mEditHint = new QLabel(tr("Edit mode: the original files can be renamed, copied and deleted. <a href=\"off\" style=\"color: white\">Turn off</a>"));
	mEditHint->setObjectName("editHint");
	mEditHint->setTextFormat(Qt::RichText);
	mEditHint->setWordWrap(true);
	mEditHint->setMargin(6);
	mEditHint->setStyleSheet("background: #b3261e; color: white; font-weight: bold;");
	mEditHint->hide();
	connect(mEditHint, &QLabel::linkActivated, this, [this] { mEditMode->setChecked(false); });
	column->addWidget(mEditHint);
	column->addWidget(mList, 1);

	mInfo = new QLabel;
	mInfo->setObjectName("info");
	mInfo->setTextFormat(Qt::RichText);
	mInfo->setMargin(4);
	mInfo->setTextInteractionFlags(Qt::TextBrowserInteraction);		// also by keyboard
	mInfo->hide();
	connect(mInfo, &QLabel::linkActivated, this, [this](const QString &link) {
		if(link == "more")		   mEntries->loadMore();
		else if(link == "folders") chooseDuplicates();
		else					   sortNow([this] { mEntries->sort(); });
	});
	column->addWidget(mInfo);

	mDetail = new DetailPanel;
	mDetail->preview()->setChooser([this](DataBase::Id entry, qint64 ms) { chooseThumb(entry, ms, false); });
	mDetail->preview()->setRemover([this](DataBase::Id entry, const QList<qint64> &before, const QList<qint64> &keep) { removeFrames(entry, before, keep); });
	mDetail->preview()->addStripAction(mFrames);
	connect(mDetail, &DetailPanel::previewRequested, this, &MainWin::showPreview);
	connect(mDetail, &DetailPanel::openRequested, this, &MainWin::openOriginal);
	connect(mDetail, &DetailPanel::editRequested, this, &MainWin::editDetails);
	connect(mDetail, &DetailPanel::failed, this, &MainWin::unreachable);

	mSplitter = new QSplitter;
	mSplitter->addWidget(mTree);
	mSplitter->addWidget(center);
	mSplitter->addWidget(mDetail);
	mSplitter->setSizes({240, 760, 280});
	mSplitter->setStretchFactor(1, 1);
	mSplitter->setCollapsible(1, false);
	setCentralWidget(mSplitter);

	mCount = new QLabel;
	mCount->setObjectName("count");
	statusBar()->addWidget(mCount, 1);
	// The status bar hides it for a message, but shows it again on top of the message
	// when its height changes, as it does when the job bar disappears
	connect(statusBar(), &QStatusBar::messageChanged, this, &MainWin::showCount);
	mJobBar = new JobBar;
	connect(mJobBar, &JobBar::continueRequested, this, &MainWin::continueReading);
	connect(mJobBar, &JobBar::listRequested, this, &MainWin::showJobs);
	// the button there means everything, or else the next one would start at once
	connect(mJobBar, &JobBar::pauseRequested, this, [this] { mQueue->setAll(ScanOrder::Waiting, ScanOrder::Paused); });
	connect(mJobBar, &JobBar::described, this, [this](const Job *job, const QString &text, const QString &item, const QString &details, double fraction) {
		for(const Active &one : std::as_const(mActive)) if((one.job == job) && (one.order != 0)) mQueue->showProgress(one.order, text, item, details, fraction);
	});
	connect(mQueue, &ScanQueue::changed, this, [this] {
		mJobBar->setWaiting(mQueue->count(ScanOrder::Waiting));
		if(mActive.isEmpty()) updateOffer();
	});
	statusBar()->addPermanentWidget(mJobBar);
	statusBar()->addPermanentWidget(mSize);

	mLive = new QTimer(this);
	mLive->setSingleShot(true);
	mLiveInterval = LiveInterval;
	connect(mLive, &QTimer::timeout, this, &MainWin::showNews);
	mAgain = new QTimer(this);
	mAgain->setSingleShot(true);
	mAgain->setInterval(5000);
	connect(mAgain, &QTimer::timeout, this, [this] { loadFolders(); });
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
	for(QAction *refresh : {mRefresh, mRefreshFolder, mRefreshSelected}) refresh->setIcon(Icons::get("refresh-cw"));
	mRetry->setIcon(Icons::get("triangle-alert"));
	mEdit->setIcon(Icons::get("pencil"));
	mStatistics->setIcon(Icons::get("chart-pie"));
	mMediumStatistics->setIcon(Icons::get("chart-pie"));
	mRemove->setIcon(Icons::get("trash-2"));
	mExport->setIcon(Icons::get("external-link"));
	mImport->setIcon(Icons::get("import"));
	mCompact->setIcon(Icons::get("shrink"));
	mSettings->setIcon(Icons::get("settings"));
	mPassword->setIcon(Icons::get("lock"));
	mEncrypt->setIcon(Icons::get("lock"));
	mQuit->setIcon(Icons::get("log-out"));
	mAbout->setIcon(Icons::get("info"));
	// half visible while it is off; the colour of a selection is too dark on some systems
	const QColor text = palette().color(QPalette::Active, QPalette::Text), base = palette().color(QPalette::Active, QPalette::Base);
	const QColor off((text.red() + base.red()) / 2, (text.green() + base.green()) / 2, (text.blue() + base.blue()) / 2);
	mRegex->setIcon(Icons::pixmap("regex", 16, mRegex->isChecked() ? palette().color(QPalette::Active, QPalette::Link) : off, devicePixelRatioF()));
	mUp->setIcon(Icons::get("folder-up"));
	mPreview->setIcon(Icons::get("image"));
	mOpenOriginal->setIcon(Icons::get("external-link"));
	mOpenFolder->setIcon(Icons::get("folder"));
	mDetails->setIcon(Icons::get("pencil"));
	mFrames->setIcon(Icons::get("film"));
	mRenameOriginal->setIcon(Icons::get("pencil"));
	mCopyOriginals->setIcon(Icons::get("copy-plus"));
	mDeleteOriginals->setIcon(Icons::get("trash-2"));
	updateOrder();

	mDetail->updateIcons();
	mFolders->updateIcons();
	mTree->viewport()->update();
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
	const bool idle	  = mActive.isEmpty();
	const bool scans  = idle || isScanning();		// more can wait behind them
	const bool medium = open && (currentMedium() != FolderRecord::TopLevel);
	const bool chosen = open && mList->currentIndex().isValid();
	const bool entry  = chosen && !mEntries->item(mList->currentIndex().row()).isFolder;
	const bool media  = entry && (mEntries->item(mList->currentIndex().row()).type != FileType::GT_UNKNOWN);

	mNew->setEnabled(idle);
	mOpen->setEnabled(idle);
	mClose->setEnabled(open && idle);
	mAdd->setEnabled(open && scans);
	mRefresh->setEnabled(medium && scans);
	mRefreshFolder->setEnabled(medium && scans && (currentFolder() != currentMedium()));
	mRefreshSelected->setEnabled(open && scans && mList->selectionModel()->hasSelection());
	mRetry->setEnabled(medium && scans);
	mShowFailed->setEnabled(medium);
	mJobs->setEnabled(open);
	mEdit->setEnabled(medium && scans);		// a scan knows the medium by its number, not by its name
	mRenameFolder->setEnabled(medium && idle && (mRenaming == nullptr) && mTree->currentIndex().parent().parent().isValid());
	mMediumStatistics->setEnabled(medium);
	mRemove->setEnabled(medium && idle);
	mImport->setEnabled(open && idle);
	mCompact->setEnabled(open && idle);
	mSettings->setEnabled(open && idle);
	mPassword->setEnabled(open && idle && mDB->isProtected());
	mEncrypt->setEnabled(open && idle && !mDB->isWhollyEncrypted());
	mStatistics->setEnabled(open);
	mExport->setEnabled(open && idle);
	mPreview->setEnabled(entry);
	mOpenOriginal->setEnabled(media);
	mOpenFolder->setEnabled(chosen);
	mDetails->setEnabled(entry);
	mFrames->setEnabled(entry && (mEntries->item(mList->currentIndex().row()).type == FileType::GT_VIDEO));
	mUp->setEnabled(open && mTree->currentIndex().parent().isValid());

	mChooseFolders->setEnabled(open);
	mNaming->setEnabled(open && idle);		// a scan would go on with the old ones
	mSelectSurplus->setVisible(open && mEntries->isDuplicates());
	mSelectSurplus->setEnabled(open && mEntries->isDuplicates() && (mEntries->fileCount() > 0));

	const QModelIndexList selected = mEntries->isDuplicates() ? mList->selectionModel()->selectedIndexes() : QModelIndexList();
	mApart->setVisible(open && mEntries->isDuplicates());
	mApart->setEnabled(open && !selected.isEmpty());
	mTogetherAgain->setVisible(open && mEntries->isDuplicates() && mEntries->choice().apart);
	mTogetherAgain->setEnabled(open && std::any_of(selected.cbegin(), selected.cend(), [this](const QModelIndex &index) { return mEntries->item(index.row()).apart; }));

	const bool		editing = mEditMode->isChecked();
	const qsizetype files = (editing && open && idle) ? selectedFiles().size() : 0;
	mRenameOriginal->setEnabled(files == 1);
	mCopyOriginals->setEnabled(files > 0);
	mDeleteOriginals->setEnabled(files > 0);
	for(QAction *change : {mRenameOriginal, mCopyOriginals, mDeleteOriginals}) {
		change->setVisible(editing);
		change->setToolTip(idle ? QString() : tr("Not while something else is running, e.g. a medium is being read"));
	}
}

// Asks for the password if there is one. False without a message: cancelled.
// The first time in the background: the server may be gone, or a catalog of an older
// version has to be converted.
bool MainWin::openCatalogFile(DataBase *db, const QString &title, const QString &password, QString &error)
{
	struct Result {
		bool	ok = false;
		bool	needsPassword = false;
		QString error;
	};
	Result	   result;
	const auto open = [&](const QString &password) {
		const auto done = std::make_shared<Result>();
		if(!Background::run(this, tr("Opening the catalog ..."), [done, file = db->file(), password] {
			DataBase probe;
			probe.setFile(file);
			done->ok			= probe.init() && probe.open(password);
			if(done->ok) FilmRecord::fill(&probe);		// a catalog of an older version, only once
			done->needsPassword = probe.needsPassword();
			done->error			= probe.errorText();
		})) return false;
		result = *done;
		if(result.ok) {		// the password is known now
			result.ok	 = db->open();
			result.error = db->errorText();
		}
		return true;
	};

	if(!open(password)) return false;
	for(QString problem; !result.ok && result.needsPassword; problem = result.error) {
		QString		  text	  = tr("Password for \"%1\":").arg(plain(QFileInfo(db->file()).completeBaseName()));
		bool		  entered = false;
		if(!problem.isEmpty()) text.prepend(problem + "\n\n");
		const QString password = QInputDialog::getText(this, title, text, QLineEdit::Password, QString(), &entered);
		if(!entered) return false;
		if(password.isEmpty()) continue;

		if(!open(password)) return false;
	}

	error = result.error;
	return result.ok;
}

bool MainWin::useCatalog(const QString &fileName, bool create, const QString &password)
{
	const QString title = create ? tr("New catalog") : tr("Open catalog");
	const Hold	  hold(this);

	if(!mActive.isEmpty()) return false;

	if(create && (mDB != nullptr) && (QFileInfo(fileName) == QFileInfo(mDB->file()))) {
		QMessageBox::critical(this, title, tr("This catalog is open and cannot be overwritten."));
		return false;
	}

	DataBase *db = new DataBase();
	QString	  error;

	db->setFile(fileName);
	bool ok = db->init();
	if(ok && create) {
		ok	  = db->create(password, DataBase::WholeFile);
		error = db->errorText();
	} else if(ok) {
		ok = openCatalogFile(db, title, password, error);
	}
	if(!ok) {
		// without an error the user gave up
		if(!error.isEmpty()) QMessageBox::critical(this, title, tr("%1 cannot be opened.").arg(plain(QDir::toNativeSeparators(fileName))) + "\n\n" + error);
		delete db;
		return false;
	}

	if(!finishWrites()) {
		delete db;
		return false;
	}
	replaceCatalog(db);
	mReaders = std::make_unique<Readers>(fileName);
	mEntries->setReaders(&mReaders->list, &mReaders->thumbs, &mReaders->hits);

	const QString name = QFileInfo(fileName).completeBaseName();
	setWindowTitle((mDB->isWhollyEncrypted() ? tr("%1 (encrypted)").arg(name) : mDB->isProtected() ? tr("%1 (partly encrypted)").arg(name) : name) + " - Thumbarium");
	AppSettings().setValue("lastCatalog", QFileInfo(fileName).absoluteFilePath());
	SealedText::use(mDB);
	if(create) DuplicateChoice::forget(fileName);		// of another one that was replaced
	mQueue->open(fileName, create);
	findEntered();
	loadFolders(true);
	loadFileTypes();
	loadUnfinished();
	showUnseen();
	updateActions();
	if(mQueue->orders().size() > 1) showJobs();		// remembered from the last time

	return true;
}

// Its ids mean something else in another catalog
void MainWin::replaceCatalog(DataBase *db)
{
	DataBase *old = mDB;

	mEntries->setReaders(nullptr, nullptr, nullptr);
	mDetail->clear();
	delete mUnreadableWin;
	mUnreadableWin = nullptr;
	mReaders.reset();
	mWriting = 0;
	mRenaming.reset();
	mRenamed.reset();
	mDB		 = db;
	if((old != nullptr) && ((db == nullptr) || !old->sharesPassword(*db))) old->forgetPassword();
	delete old;

	mExpanded = {FolderRecord::TopLevel};
	mUnfinished.clear();
	mQueue->open(QString(), false);
	SealedText::use(nullptr);
	mAgain->stop();
	mJobBar->finish();
	mJobBar->offer(QString(), QString());
	mReachable		= true;
	mReloadLater	= false;
	mFoldersLoading = false;
	mNewNames		= false;
	mNewContent		= false;
	mAskingMedia	= false;
	mMediaAsked.invalidate();
	mFolders->setTree(std::make_shared<FolderTree>());
}

void MainWin::closeCatalog()
{
	const Hold hold(this);

	if((mDB == nullptr) || !mActive.isEmpty() || !finishWrites() || !mActive.isEmpty()) return;

	replaceCatalog(nullptr);
	mEditMode->setChecked(false);
	{
		const QSignalBlocker block(mType);
		mType->setCurrentIndex(0);
		while(mType->count() > FixedFilters) mType->removeItem(FixedFilters);
	}
	setWindowTitle("Thumbarium");
	updateCount();
	updateActions();
}

// What is opened first. A catalog given on the command line goes before the setting.
void MainWin::openFirst(const QString &given)
{
	const AppSettings settings;
	const int		  start = settings.value("start", LastCatalog).toInt();
	const bool		  fixed = (start == FixedCatalog);

	if(!given.isEmpty()) {
		useCatalog(given, false);
		return;
	}
	const QString file = fixed ? settings.value("startCatalog").toString() : (start == NoCatalog) ? QString() : settings.value("lastCatalog").toString();
	if(file.isEmpty()) return;

	const auto there = std::make_shared<bool>(false);
	if(!Background::run(this, tr("Opening the catalog ..."), [there, file] { *there = QFileInfo::exists(file); })) return;
	if(*there) useCatalog(file, false);
	else if(fixed) QMessageBox::warning(this, tr("Open catalog"), tr("The catalog that is to be opened at the start is not there: %1").arg(plain(QDir::toNativeSeparators(file))));
}

void MainWin::chooseStart(int start)
{
	AppSettings settings;

	if(start == FixedCatalog) {
		const QString now  = settings.value("startCatalog").toString();
		const QString file = QFileDialog::getOpenFileName(this, tr("Open this catalog at every start"), !now.isEmpty() ? now : (mDB != nullptr) ? mDB->file() : settings.value("lastCatalog").toString(), tr("Thumbarium catalog (*.thumbarium)"));
		if(!file.isEmpty()) {
			settings.setValue("startCatalog", QFileInfo(file).absoluteFilePath());
			settings.setValue("start", start);
		}
	} else {
		settings.setValue("start", start);
	}
	updateStart();
}

void MainWin::updateStart()
{
	const AppSettings settings;
	const QString	  fixed	  = QFileInfo(settings.value("startCatalog").toString()).completeBaseName();
	const int		  start	  = settings.value("start", LastCatalog).toInt();
	const auto		  actions = mStart->actions();

	for(QAction *action : actions) {
		if(action->data().toInt() == FixedCatalog) action->setText(fixed.isEmpty() ? tr("Open a &certain catalog ...") : tr("Open a &certain catalog (%1) ...").arg(QString(fixed).replace('&', "&&")));
		action->setChecked(action->data().toInt() == start);
	}
}

void MainWin::newCatalog()
{
	const Hold hold(this);

	QFileDialog dialog(this, tr("New catalog"), QFileInfo(AppSettings().value("lastCatalog").toString()).path(), tr("Thumbarium catalog (*.thumbarium)"));

	dialog.setAcceptMode(QFileDialog::AcceptSave);
	dialog.setDefaultSuffix("thumbarium");
	dialog.setOption(QFileDialog::DontConfirmOverwrite);		// asked below, with what would be lost

	if(!dialog.exec() || dialog.selectedFiles().isEmpty()) return;
	if(!confirmReplace(dialog.selectedFiles().constFirst())) return;

	PasswordWin protection(PasswordWin::NewCatalog, this);
	// it takes nothing in before somebody says what
	if(protection.exec() && useCatalog(dialog.selectedFiles().constFirst(), true, protection.password())) editSettings();
}

bool MainWin::confirmReplace(const QString &fileName)
{
	if(!QFileInfo::exists(fileName)) return true;

	QMessageBox box(QMessageBox::Warning, tr("New catalog"), tr("%1 exists already. Replace it with an empty catalog?").arg(plain(QDir::toNativeSeparators(fileName))), QMessageBox::Cancel, this);
	box.setInformativeText(tr("All its previews and the details you entered are lost for good."));
	QPushButton *replace = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
	box.setDefaultButton(QMessageBox::Cancel);
	box.exec();
	return box.clickedButton() == replace;
}

void MainWin::openCatalog()
{
	const Hold hold(this);

	const QString fileName = QFileDialog::getOpenFileName(this, tr("Open catalog"), QFileInfo(AppSettings().value("lastCatalog").toString()).path(), tr("Thumbarium catalog (*.thumbarium)"));

	if(!fileName.isEmpty()) useCatalog(fileName, false);
}

// Reads the tree in the background, then the list
void MainWin::loadFolders(bool another)
{
	if((mReaders == nullptr) || (mFoldersLoading && !another)) return;

	const auto tree = std::make_shared<FolderTree>();
	mFoldersLoading = true;
	mReaders->folders.add([this, tree, another](const CatalogReader::Reading &reading) {
		QElapsedTimer timer;
		timer.start();
		if(!tree->load(reading)) return false;
		const int needed = static_cast<int>(timer.elapsed());
		reading.deliver([this, tree, another, needed] {
			// a large catalog is not read all the time
			mLiveInterval = qMax(LiveInterval, 10 * needed);
			treeLoaded(tree, another);
		});
		return true;
	}, [this] {
		mFoldersLoading = false;
		unreachable();
	});
}

// Keeps selection and open branches
void MainWin::treeLoaded(const FolderTreePointer &tree, bool another)
{
	const DataBase::Id selected = currentFolder();

	const bool		   again	= !mReachable;

	mFoldersLoading = false;
	if(again) {
		mReachable = true;
		loadFileTypes();
		loadUnfinished();
	}
	if(another || !mFolders->tree()->isSame(*tree)) {
		const int			 scrolled = mTree->verticalScrollBar()->value();
		const QSignalBlocker block(mTree->selectionModel());
		mFolders->setTree(tree);
		const QSet<DataBase::Id> expanded = mExpanded;
		for(DataBase::Id folder : expanded) {
			const QModelIndex index = mFolders->find(folder);
			if(index.isValid()) mTree->expand(index);
			else				mExpanded.remove(folder);
		}
		const QModelIndex index = mFolders->find(selected);
		mTree->setCurrentIndex(index.isValid() ? index : mFolders->index(0, 0));
		mTree->verticalScrollBar()->setValue(scrolled);
	}
	mEntries->setTree(tree);
	bool renamed = false;
	if(mRenamed.has_value()) {
		const int node = tree->find(mRenamed->folder);
		renamed = (node < 0) || (tree->nodes().at(node).name == mRenamed->name);		// not one that was on its way
		if(renamed && !another && (node >= 0) && (mRenamed->choice != nullptr)) mRenamed->choice->save(mDB->file(), *tree);
		if(renamed || another) mRenamed.reset();
	}
	mEntries->setChoice(DuplicateChoice::load(mDB->file(), *tree));

	if(another || (selected != currentFolder())) loadEntries(Another);
	else if(!mActive.isEmpty() && mEntries->isSearch() && !mFullReload) mEntries->loadNew();		// what was found stays valid
	else if(!mEntries->isBusy()) loadEntries(Quiet);
	else if(mActive.isEmpty() || mFullReload) mReloadLater = true;		// what it finds until then can be seen
	mFullReload = false;
	if(renamed && mList->currentIndex().isValid()) entryChanged();
	if(again) {
		mEntries->retryThumbs();
		if(mList->currentIndex().isValid()) entryChanged();
	}
	updateActions();
}

// The filter offers the file types that are in the catalog, below the fixed ones
void MainWin::loadFileTypes()
{
	if(mReaders == nullptr) return;

	mReaders->slow.add([this](const CatalogReader::Reading &reading) {
		EntryModel::FileTypes types;
		if(!EntryModel::fileTypes(reading, types)) return false;
		reading.deliver([this, types] {
			const QString chosen = mType->currentData().toString();
			const int	  index	 = mType->currentIndex();
			{
				const QSignalBlocker block(mType);
				while(mType->count() > FixedFilters) mType->removeItem(FixedFilters);
				for(const QStringList &names : {types.media, types.other}) {
					if(!names.isEmpty()) mType->insertSeparator(mType->count());
					for(const QString &name : names) mType->addItem(name, name);
				}
				mType->setCurrentIndex(chosen.isEmpty() ? index : qMax(0, mType->findData(chosen)));
			}
			if(mType->currentData().toString() != chosen) loadEntries(Another);
		});
		return true;
	});
}

// Media that were not read to the end
void MainWin::loadUnfinished()
{
	if(mReaders == nullptr) return;

	mReaders->slow.add([this](const CatalogReader::Reading &reading) {
		const int				   page = 20000;
		QHash<DataBase::Id, qint64> folders;
		QSqlQuery				   query = reading.db.newQuery();
		query.setForwardOnly(true);

		// "status <> 0" lets SQLite use the small index of unfinished files
		query.prepare("SELECT id, folder FROM Entry WHERE status <> 0 AND status = ? AND id > ? ORDER BY id LIMIT ?");
		for(int status : {EntryRecord::ES_PENDING, EntryRecord::ES_WORKING, EntryRecord::ES_SUSPECT, EntryRecord::ES_OUTDATED, EntryRecord::ES_PARTIAL}) {
			DataBase::Id last = 0;
			for(int count = page; count == page;) {
				if(reading.isStopped()) return false;
				query.bindValue(0, status);
				query.bindValue(1, last);
				query.bindValue(2, page);
				if(!query.exec()) return false;
				for(count = 0; query.next(); count++) {
					last = query.value(0).toLongLong();
					folders[query.value(1).toLongLong()]++;
				}
				if(query.lastError().isValid()) return false;
				query.finish();
			}
		}
		FolderTree tree;
		if(!tree.load(reading)) return false;

		// imported ones have no place to be read from
		QHash<DataBase::Id, Unfinished> media;
		if(!query.exec("SELECT folder, scanned FROM Medium")) return false;
		while(query.next()) {
			const DataBase::Id medium = query.value(0).toLongLong();
			media.insert(medium, {medium, 0, query.value(1).toLongLong() == 0, QString()});
		}
		if(query.lastError().isValid()) return false;
		for(auto it = folders.cbegin(); it != folders.cend(); ++it) {
			const auto medium = media.find(tree.medium(it.key()));
			if(medium != media.end()) medium->files += it.value();
		}

		QList<Unfinished> result;		// the latest first
		for(const Unfinished &medium : std::as_const(media)) {
			if((medium.files == 0) && !medium.names) continue;
			result << medium;
			result.last().name = tree.path(medium.medium);
		}
		std::sort(result.begin(), result.end(), [](const Unfinished &a, const Unfinished &b) { return a.medium > b.medium; });
		reading.deliver([this, result] {
			mUnfinished = result;
			updateOffer();
		});
		return true;
	});
}

QList<MainWin::Unfinished> MainWin::openMedia() const
{
	QList<Unfinished> result;

	for(const Unfinished &medium : mUnfinished) if(mQueue->ofMedium(medium.medium) == nullptr) result << medium;
	return result;
}

// What "Continue" in the status bar would do: paused jobs come first
void MainWin::updateOffer()
{
	QStringList lines;
	qint64		files = 0;

	if(const int paused = mQueue->count(ScanOrder::Paused); paused > 0) {
		for(const ScanOrder &order : mQueue->orders()) if(order.state == ScanOrder::Paused) lines << order.title();
		mJobBar->offer((paused == 1) ? tr("Not finished: %1").arg(lines.constFirst()) : tr("%n job(s) not finished", nullptr, paused), lines.join('\n'));
		return;
	}
	for(const ScanOrder &order : mQueue->orders()) if((order.state == ScanOrder::Waiting) && order.missing) lines << order.title();
	if(!lines.isEmpty()) {
		mJobBar->offer(tr("Waiting for the medium \"%1\", please connect it").arg(lines.constFirst()), lines.join('\n'), false);
		return;
	}
	const QList<Unfinished> media = openMedia();
	for(const Unfinished &medium : media) {
		files += medium.files;
		lines << (medium.names ? tr("%1: not all names are known yet").arg(medium.name) : medium.name + ": " + tr("%Ln file(s)", nullptr, static_cast<int>(medium.files)));
	}
	if(media.isEmpty()) mJobBar->offer(QString(), QString());
	else				mJobBar->offer((files > 0) ? tr("%Ln file(s) not read yet", nullptr, static_cast<int>(files)) : tr("A medium is not read to the end"), lines.join('\n'));
}

void MainWin::unreachable()
{
	mReachable = false;
	mAgain->start();
	updateCount();
}

// Before the user changes something
bool MainWin::checkCatalog()
{
	if(mDB == nullptr) return false;

	// with a connection of its own: the one of the window must not wait for a server
	const auto there = std::make_shared<bool>(false);
	if(!Background::run(this, tr("Opening the catalog ..."), [there, file = mDB->file()] {
		DataBase probe;
		probe.setFile(file);
		*there = probe.init() && probe.open();
	})) return false;
	if(*there && (mDB != nullptr) && mDB->revive()) return true;
	QMessageBox::warning(this, "Thumbarium", tr("The catalog cannot be reached. Is its drive connected?"));
	return false;
}

DataBase::Id MainWin::currentFolder() const
{
	return mTree->currentIndex().isValid() ? mTree->currentIndex().data(FolderModel::IdRole).toLongLong() : FolderRecord::TopLevel;
}

DataBase::Id MainWin::currentMedium(QString *name) const
{
	QModelIndex index = mTree->currentIndex();

	// below "All media" come the media
	while(index.parent().parent().isValid()) index = index.parent();
	if(!index.parent().isValid()) return FolderRecord::TopLevel;
	if(name != nullptr) *name = index.data().toString();

	return index.data(FolderModel::IdRole).toLongLong();
}

void MainWin::folderChanged()
{
	if(mDB == nullptr) return;

	for(const Active &one : std::as_const(mActive)) if(ScanJob *job = qobject_cast<ScanJob *>(one.job)) job->prefer(currentFolder());
	loadEntries(Another);
	updateActions();
}

void MainWin::goUp()
{
	const QModelIndex parent = mTree->currentIndex().parent();
	if(parent.isValid()) mTree->setCurrentIndex(parent);
}

void MainWin::loadEntries(Loading loading)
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

	if(loading == Another) {
		mAnother   = true;
		mKeepEntry = 0;
		mKeepFiles.clear();
	} else {
		mFollow = (loading == Filtered);
		keepPlace();
	}
	mEntries->load(currentFolder(), filter, loading == Quiet);
	if(mDelegate->showsPath() != mEntries->isSearch()) {
		mDelegate->setShowPath(mEntries->isSearch());
		setThumbSize(mSize->value());
	}
	updateCount();
}

// The list is about to be replaced
void MainWin::keepPlace()
{
	const QModelIndex current = mList->currentIndex();

	if(mAnother) return;
	if(current.isValid()) {
		mKeepEntry	 = mEntries->item(current.row()).id;
		mKeepFolder	 = mEntries->item(current.row()).isFolder;
		mKeepVisible = mList->visualRect(current).intersects(mList->viewport()->rect());
	}
	// Exactly what is selected: also nothing, or without the current one. When it comes
	// back from an empty list there is nothing new to know.
	const QModelIndexList selected = mList->selectionModel()->selectedIndexes();
	if(current.isValid() || !selected.isEmpty()) {
		mKeepFiles.clear();
		mKeepSelected = current.isValid() && mList->selectionModel()->isSelected(current);
		if(current.isValid()) mKeepCurrent = keptOf(mEntries->item(current.row()));
		for(const QModelIndex &index : selected) {
			const EntryModel::Item &item = mEntries->item(index.row());
			if(!item.isFolder) mKeepFiles.insert(item.id, keptOf(item));
		}
	}
	mKeepScroll = mList->verticalScrollBar()->value();
	mKeepTop	= 0;
	if((mKeepScroll > 0) && (mEntries->rowCount() > 0)) {
		const int top  = firstVisible();
		mKeepTop	   = mEntries->item(top).id;
		mKeepTopFolder = mEntries->item(top).isFolder;
		mKeepOffset	   = mList->visualRect(mEntries->index(top)).top();
	}
}

// Row by row they lie in the order of their numbers, the last ones perhaps not yet
int MainWin::firstVisible() const
{
	int low = 0, high = qMax(0, mEntries->rowCount() - 1);

	while(low < high) {
		const int	middle = (low + high) / 2;
		const QRect place  = mList->visualRect(mEntries->index(middle));
		if(place.isValid() && (place.bottom() < 0)) low = middle + 1;
		else										high = middle;
	}
	return low;
}

// The user wants another order: the selected file is what counts, not the place
void MainWin::sortNow(const std::function<void()> &sort)
{
	mFollow = true;
	sort();
	mFollow = false;
}

// The same file: maybe changed, or renamed just now, but not both
bool MainWin::isKept(const Kept &before, const EntryModel::Item &item)
{
	return (before.folder == item.folder) && ((before.name == item.name) || ((before.size == item.size) && (before.modified == item.modified)));
}

// Where the current one is now, -1 if it is not there
int MainWin::keptRow() const
{
	if(mKeepEntry == 0) return -1;
	const int row = mKeepFolder ? mEntries->rowOfFolder(mKeepEntry) : mEntries->rowOf(mKeepEntry);
	return ((row >= 0) && (mKeepFolder || isKept(mKeepCurrent, mEntries->item(row)))) ? row : -1;
}

// "row": see keptRow(). Without it the others stay selected.
void MainWin::selectKept(int row)
{
	QItemSelection files;
	int			   first = -1;

	if(row >= 0) mList->selectionModel()->setCurrentIndex(mEntries->index(row), QItemSelectionModel::NoUpdate);
	if((row >= 0) && mKeepFolder && mKeepSelected) files.select(mEntries->index(row), mEntries->index(row));
	// in ranges, one by one would take forever
	for(int i = mEntries->folderCount(); !mKeepFiles.isEmpty() && (i <= mEntries->rowCount()); i++) {
		bool wanted = false;
		if(i < mEntries->rowCount()) {
			const auto kept = mKeepFiles.constFind(mEntries->item(i).id);
			wanted = (kept != mKeepFiles.constEnd()) && isKept(*kept, mEntries->item(i));
		}
		if(wanted && (first < 0)) first = i;
		if(wanted || (first < 0)) continue;
		files.select(mEntries->index(first), mEntries->index(i - 1));
		first = -1;
	}
	mList->selectionModel()->select(files, QItemSelectionModel::ClearAndSelect);
}

void MainWin::restorePlace()
{
	const int row = keptRow();

	if(mAnother) {
		mList->setBatchSize(LayoutBatch);
		mList->scrollToTop();
	} else {
		const int  top	  = (mFollow || (mKeepTop == 0)) ? -1 : mKeepTopFolder ? mEntries->rowOfFolder(mKeepTop) : mEntries->rowOf(mKeepTop);
		const bool scroll = (row >= 0) && (mFollow || mKeepVisible);
		// what is laid out later cannot be scrolled to; before, there was enough for this place
		mList->setBatchSize(qMax(mList->batchSize(), qMax(top, scroll ? row : 0) + LayoutBatch));
		mList->doItemsLayout();
		mList->verticalScrollBar()->setValue(mKeepScroll);
		if(top >= 0) mList->verticalScrollBar()->setValue(mKeepScroll + mList->visualRect(mEntries->index(top)).top() - mKeepOffset);
	}
	const bool follow = mAnother || mFollow || mKeepVisible;
	mAnother	 = false;
	mKeepChanged = false;
	if((row >= 0) || !mKeepFiles.isEmpty()) {
		const QSignalBlocker block(mList->selectionModel());
		selectKept(row);
		if(follow && (row >= 0)) mList->scrollTo(mEntries->index(row));
	}
	// Nothing to show again for the same file: that would take away the picture
	// that was chosen of a film
	if((row < 0) || (mDetail->entry() != mKeepEntry) || (mDetailStamp != EntryModel::stamp(mEntries->item(row)))) entryChanged();
	else updateActions();
	updateCount();
}

// The whole list is there
void MainWin::listLoaded(bool quietly)
{
	// Later nothing moves by itself, somebody may be looking at it
	if(!quietly && !mEntries->isSorted() && !mList->currentIndex().isValid() && (mList->verticalScrollBar()->value() == 0)) mEntries->sort();

	// some may have come only after the first ones
	const int row = keptRow();
	if(!mKeepChanged && ((row >= 0) || !mKeepFiles.isEmpty()) && (!mList->currentIndex().isValid() || (mList->currentIndex().row() == row))) selectKept(row);
	mKeepEntry = 0;
	mKeepFiles.clear();
	mFollow	   = false;
	updateInfo();
	updateActions();
	lookForMedia();

	if(mReloadLater) {
		mReloadLater = false;
		loadEntries(Quiet);
	} else if(isScanning()) {
		// a question for these files may have been dropped for this list
		mNewContent = true;
		announceNews();
	}
}

void MainWin::filterChanged()
{
	if(mDB != nullptr) loadEntries(Filtered);
}

void MainWin::sortingChanged()
{
	updateOrder();
	sortNow([this] { mEntries->setSorting(static_cast<EntryModel::SortKey>(mSort->currentIndex()), mDescending->isChecked() ? Qt::DescendingOrder : Qt::AscendingOrder); });
	if(!mList->currentIndex().isValid()) mList->scrollToTop();
	mKeepEntry = 0;
	mKeepFiles.clear();
}

void MainWin::showCount()
{
	mCount->setText(statusBar()->currentMessage().isEmpty() ? mCountText : QString());
}

void MainWin::updateCount()
{
	QStringList parts;

	if(mEntries->folderCount() > 0) parts << tr("%n folder(s)", nullptr, mEntries->folderCount());
	if((mEntries->fileCount() > 0) || parts.isEmpty()) parts << tr("%n file(s)", nullptr, mEntries->fileCount()) + (mEntries->hasMore() ? QString("+") : QString());
	const qsizetype selected = mList->selectionModel()->selectedIndexes().size();
	if(selected > 1) parts << tr("%n selected", nullptr, static_cast<int>(selected));
	mCountText = parts.join(", ");
	showCount();

	QString hint;
	if(mDB == nullptr) {
		hint = tr("Create a new catalog or open an existing one.");
	} else if((mEntries->rowCount() == 0) && !mEntries->isBusy() && !mFoldersLoading) {
		if(!mReachable)									   hint = tr("The catalog cannot be reached, trying again ...");
		else if(mFolders->rowCount(mFolders->index(0, 0)) == 0) hint = tr("The catalog is still empty. \"Add medium\" reads a CD, a disk or a folder.");
		else if(mEntries->isTooComplex())				   hint = tooComplexText();
		else if(!mEntries->filterError().isEmpty())		   hint = tr("This is not a valid regular expression: %1").arg(mEntries->filterError());
		else if(mEntries->isSearch())					   hint = (mEntries->type() == EntryModel::DuplicateAlbums) ? tr("No album is there more than once in the chosen folders.") : (mEntries->type() == EntryModel::DuplicatePhotos) ? tr("No photo is there more than once in the chosen folders.") : mEntries->isFolders() ? tr("No series is there more than once. They are looked for in the folders that are never searched for films.") : mEntries->isDuplicates() ? tr("No film is there more than once.") : tr("Nothing found.");
		else											   hint = tr("There are no files here.");
	}
	mHint->setText(hint);
	mHint->setVisible(!hint.isEmpty());
	updateInfo();
}

QString MainWin::tooComplexText()
{
	return tr("This regular expression is too complex, so the search was stopped. Please write it more simply, for example without repetitions inside repetitions.");
}

// The line below the list
void MainWin::updateInfo()
{
	const auto	  link = [](const char *name, const QString &text) { return QString("<a href=\"%1\">%2</a>").arg(QString::fromLatin1(name), text.toHtmlEscaped()); };
	const QString count = QLocale().toString(mEntries->fileCount());
	QStringList	  parts;

	if(mDB == nullptr) {
		mInfo->clear();
		mInfo->hide();
		return;
	}
	if(!mReachable) parts << tr("The catalog cannot be reached, trying again ...").toHtmlEscaped();
	else if(mEntries->isBusy() && mEntries->isSearch()) parts << tr("Searching, %1 % done ...").arg(static_cast<int>(mEntries->progress() * 100)).toHtmlEscaped();
	if(mEntries->isTooComplex() && (mEntries->rowCount() > 0)) parts << tooComplexText().toHtmlEscaped();
	if(mEntries->isDuplicates() && !mEntries->isBusy()) {
		const EntryModel::DuplicateSum sum = mEntries->duplicateSum();
		const bool photos = (mEntries->type() == EntryModel::DuplicatePhotos);
		if((sum.groups > 0) && photos) parts << tr("%n photo(s) are there more than once. %1 would be free if only one of each stayed.", nullptr, sum.groups).arg(QLocale().formattedDataSize(sum.spare)).toHtmlEscaped();
		else if(sum.groups > 0) parts << tr("%n film(s) are there more than once. %1 would be free if only the best copies stayed.", nullptr, sum.groups).arg(QLocale().formattedDataSize(sum.spare)).toHtmlEscaped();
		parts << link("folders", tr("Choose folders"));
	}
	if(mEntries->isFolders() && !mEntries->isBusy()) {
		const bool albums = (mEntries->type() == EntryModel::DuplicateAlbums);
		const int groups = mEntries->duplicateSum().groups;
		if((groups > 0) && albums) parts << tr("%n album(s) are there more than once. A copy may have tracks that the others lack.", nullptr, groups).toHtmlEscaped();
		else if(groups > 0) parts << tr("%n series are there more than once. A copy may have episodes that the others lack.", nullptr, groups).toHtmlEscaped();
		parts << link("folders", tr("Choose folders"));
	}
	if(mEntries->hasMore()) parts << tr("Only %1 files are shown.").arg(count).toHtmlEscaped() + ' ' + link("more", tr("Show more"));
	if(!mEntries->isBusy() && !mEntries->isSorted()) parts << tr("Not sorted yet, so that nothing moves.").toHtmlEscaped() + ' ' + link("sort", tr("Sort now"));
	mInfo->setText(parts.join(" &nbsp; "));
	mInfo->setVisible(!parts.isEmpty());
}

// The first one at once, others not all the time
void MainWin::announceNews()
{
	if(mLive->isActive()) return;
	const qint64 since = mLastNews.isValid() ? mLastNews.elapsed() : mLiveInterval;
	mLive->start(static_cast<int>(qMax<qint64>(50, mLiveInterval - since)));
}

// What a job has done meanwhile
void MainWin::showNews()
{
	mLastNews.start();
	const bool later = mNewNames && mFoldersLoading;		// what is on its way may be older
	if(mNewNames && !later) loadFolders();
	if(mNewContent) {
		// what is visible
		const QRect area  = mList->viewport()->rect();
		const int	first = firstVisible();
		int			last  = first;
		while((last + 1 < mEntries->rowCount()) && (last - first < 2000) && (mList->visualRect(mEntries->index(last + 1)).top() <= area.bottom())) last++;
		mEntries->refresh(first, last);
	}
	mNewNames	= later;
	mNewContent = false;
	if(later) mLive->start(500);
}

void MainWin::entryChanged()
{
	const QModelIndex index = mList->currentIndex();

	if(index.isValid() && (mReaders != nullptr)) {
		const EntryModel::Item &item = mEntries->item(index.row());
		mDetailStamp = EntryModel::stamp(item);
		mDetail->showEntry(&mReaders->detail, item, *mFolders->tree());
	} else {
		mDetail->clear();
	}
	updateActions();
}

// Double click or Return
void MainWin::activate()
{
	const QModelIndex index = mList->currentIndex();
	if(!index.isValid()) return;

	if(mEntries->item(index.row()).isFolder) {
		const DataBase::Id folder = mEntries->item(index.row()).id;
		if(mEntries->isFolders()) {		// to its files, and not to what is found below it
			const QSignalBlocker type(mType), text(mSearch), date(mUseDate);
			mType->setCurrentIndex(EntryModel::AllFiles);
			mSearch->clear();
			for(QDateEdit *edit : {mFrom, mTo}) edit->setEnabled(false);
			mUseDate->setChecked(false);
		}
		const QModelIndex place = mFolders->find(folder);
		if(mTree->currentIndex() == place) loadEntries(Filtered);
		else							   mTree->setCurrentIndex(place);
	}
	else									 showPreview();
}

void MainWin::chooseDuplicates()
{
	if((mDB == nullptr) || (mReaders == nullptr)) return;
	const Hold				hold(this);
	const FolderTreePointer tree = mFolders->tree();
	const QString			file = mDB->file();
	DuplicatesWin			dialog(tree, mEntries->choice(), this);

	mReaders->slow.add([window = QPointer<DuplicatesWin>(&dialog)](const CatalogReader::Reading &reading) {
		DuplicatesWin::Films films;
		QSqlQuery			 query = reading.db.newQuery();
		query.setForwardOnly(true);
		if(!query.exec("SELECT folder, count(*) FROM Entry WHERE generictype = 3 GROUP BY folder")) return false;
		while(query.next()) films.insert(query.value(0).toLongLong(), query.value(1).toInt());
		if(query.lastError().isValid()) return false;
		reading.deliver([window, films] { if(window != nullptr) window->setFilms(films); });
		return true;
	});
	if((dialog.exec() != QDialog::Accepted) || (mDB == nullptr)) return;
	const bool changed = !(dialog.choice() == mEntries->choice());
	if(changed) {
		dialog.choice().save(file, *tree);
		mEntries->setChoice(DuplicateChoice::load(file, *mFolders->tree()));		// there may be another tree by now
	}
	if(!mEntries->isGrouped()) mType->setCurrentIndex(EntryModel::DuplicateFilms);
	else if(changed)		   loadEntries(Filtered);
}

// Only selects, what happens to them is decided later
void MainWin::selectSurplus()
{
	QSet<int> groups;

	const QList<EntryModel::Item> chosen = selectedFiles();
	for(const EntryModel::Item &item : chosen) if(item.group != 0) groups << item.group;
	const QList<int> rows = mEntries->surplus(groups);
	QItemSelection	 files;
	// in ranges, one by one would take forever
	for(qsizetype i = 0, first = 0; i < rows.size(); i++) {
		if((i + 1 < rows.size()) && (rows.at(i + 1) == rows.at(i) + 1)) continue;
		files.select(mEntries->index(rows.at(first)), mEntries->index(rows.at(i)));
		first = i + 1;
	}
	mList->selectionModel()->select(files, QItemSelectionModel::ClearAndSelect);
	statusBar()->showMessage(rows.isEmpty() ? tr("There is nothing to select: the other copies may be another film or version, have a better picture or were not read yet.") : tr("%n file(s) selected", nullptr, static_cast<int>(rows.size())), 8000);
}

// Only the catalog knows, the files stay as they are
void MainWin::markApart(bool apart)
{
	QSet<DataBase::Id> files;

	const QList<EntryModel::Item> chosen = selectedFiles();
	for(const EntryModel::Item &item : chosen) files << item.id;
	const auto pairs = mEntries->pairs(files, !apart);
	if(pairs.isEmpty()) return;
	write([pairs, apart](DataBase &db) { return FilmRecord::setApart(&db, pairs, apart); }, [this](bool ok) {
		if(!ok) QMessageBox::warning(this, tr("Duplicate films"), tr("The catalog cannot be written."));
		else if(mEntries->isDuplicates()) loadEntries(Quiet);
	});
}

void MainWin::nameFilms()
{
	if((mDB == nullptr) || (mReaders == nullptr) || !mActive.isEmpty()) return;
	const Hold hold(this);
	NamingWin  dialog(mDB->getSettings()->naming(), this);

	mReaders->slow.add([window = QPointer<NamingWin>(&dialog)](const CatalogReader::Reading &reading) {
		const int	most = 300;
		QStringList names;
		QSqlQuery	query = reading.db.newQuery();
		query.setForwardOnly(true);
		if(!query.exec("SELECT count(*) FROM Entry WHERE generictype = 3") || !query.next()) return false;
		const qint64 step = qMax<qint64>(1, query.value(0).toLongLong() / most);		// from all over the catalog
		query.finish();
		if(!query.exec("SELECT filename FROM Entry WHERE generictype = 3 ORDER BY filesize, fingerprint")) return false;
		for(qint64 i = 0; query.next() && (names.size() < most); i++) {
			if(reading.isStopped()) return false;
			if(i % step == 0) names << query.value(0).toString();
		}
		if(query.lastError().isValid()) return false;
		names.sort(Qt::CaseInsensitive);
		reading.deliver([window, names] { if(window != nullptr) window->setNames(names); });
		return true;
	});
	if((dialog.exec() != QDialog::Accepted) || (mDB == nullptr) || (mReaders == nullptr) || !mActive.isEmpty()) return;
	const FilmNaming naming = dialog.naming();
	if(naming == mDB->getSettings()->naming()) return;
	write([naming](DataBase &db) { return FilmRecord::setNaming(&db, naming); }, [this, naming, file = mDB->file()](bool ok) {
		if((mDB == nullptr) || (mDB->file() != file)) return;
		if(!ok) {
			QMessageBox::warning(this, tr("Names of films"), tr("The catalog cannot be written."));
			return;
		}
		mDB->getSettings()->setNaming(naming);
		if(mEntries->isSearch()) loadEntries(Quiet);
	});
}

// In the background, a server that is gone answers late
void MainWin::lookForMedia()
{
	if(!mEntries->isGrouped() || mAskingMedia || (mReaders == nullptr)) return;

	const FolderTreePointer tree = mFolders->tree();
	QSet<DataBase::Id>		folders, media;
	for(int row = 0; row < mEntries->rowCount(); row++) folders << mEntries->item(row).folder;
	for(DataBase::Id folder : std::as_const(folders)) media << tree->medium(folder);
	media.remove(FolderRecord::TopLevel);
	// not for every letter that is typed: this may wake up disks
	if(mMediaAsked.isValid() && (mMediaAsked.elapsed() < 60000) && mAskedMedia.contains(media)) return;
	if(media.isEmpty()) return;
	mAskingMedia = true;
	mReaders->slow.add([this, media](const CatalogReader::Reading &reading) {
		QSet<DataBase::Id> offline;
		for(DataBase::Id id : media) {
			if(reading.isStopped()) return false;
			MediumRecord medium;
			if(!medium.load(&reading.db, id) || medium.locate(true).isEmpty()) offline << id;
		}
		reading.deliver([this, offline, media] {
			mAskingMedia = false;
			mAskedMedia	 = media;
			mMediaAsked.start();
			mEntries->setOffline(offline);
		});
		return true;
	}, [this] { mAskingMedia = false; });
}

void MainWin::showPreview()
{
	const QModelIndex index = mList->currentIndex();
	if(!index.isValid() || mEntries->item(index.row()).isFolder) return;

	CatalogReader reader(mDB->file());
	PreviewWin	  preview(&reader, mEntries, index.row(), [this](DataBase::Id entry, qint64 ms) {
		chooseThumb(entry, ms, true);
	}, this);
	preview.view()->setRemover([this, window = QPointer<PreviewWin>(&preview)](DataBase::Id entry, const QList<qint64> &before, const QList<qint64> &keep) {
		removeFrames(entry, before, keep, [window] { if(window != nullptr) window->load(); });
	});
	preview.exec();
	const int row = mEntries->rowOf(preview.entry());
	if(row >= 0) mList->setCurrentIndex(mEntries->index(row));
}

// A picture of a film becomes its thumbnail. In the background: a scan may be
// writing just now.
void MainWin::chooseThumb(DataBase::Id entry, qint64 ms, bool reload)
{
	write([entry, ms](DataBase &db) { return ThumbnailRecord::chooseFrame(&db, entry, ms); }, [this, entry, reload](bool ok) {
		if(!ok) {
			QMessageBox::critical(this, tr("Use as thumbnail"), tr("The catalog cannot be written."));
			entryChanged();
			return;
		}
		mEntries->thumbChanged(entry);
		if(reload && (entry == mDetail->entry())) entryChanged();
	});
}

void MainWin::write(const std::function<bool(DataBase &)> &task, const std::function<void(bool)> &done)
{
	if(mReaders == nullptr) return;

	mWriting++;
	mReaders->writer.add([this, task, done](const CatalogReader::Reading &reading) {
		if(!task(reading.db)) return false;
		reading.deliver([this, done] {
			mWriting--;
			done(true);
		});
		return true;
	}, [this, done] {
		mWriting--;
		done(false);
	});
}

bool MainWin::finishWrites()
{
	while(mWriting > 0) {
		QProgressDialog wait(tr("Writing to the catalog ..."), QProgressDialog::tr("Cancel"), 0, 0, this);
		wait.setWindowModality(Qt::WindowModal);
		wait.setMinimumDuration(24 * 3600 * 1000);		// shown below
		QEventLoop loop;
		QTimer	   look;
		connect(&look, &QTimer::timeout, &loop, [this, &loop, &wait] { if((mWriting == 0) || wait.wasCanceled()) loop.quit(); });
		look.start(50);
		// nothing the user does may come in between
		QTimer::singleShot(500, &loop, &QEventLoop::quit);
		loop.exec(QEventLoop::ExcludeUserInputEvents);
		if(mWriting > 0) {
			wait.show();
			loop.exec();
		}
		if(mWriting == 0) break;

		wait.reset();
		QMessageBox box(QMessageBox::Warning, "Thumbarium", tr("What you changed last is not in the catalog yet, it cannot be written just now."), QMessageBox::NoButton, this);
		QPushButton *again	 = box.addButton(tr("Keep waiting"), QMessageBox::AcceptRole);
		QPushButton *discard = box.addButton(tr("Discard changes"), QMessageBox::DestructiveRole);
		QPushButton *back	 = box.addButton(QMessageBox::Cancel);
		box.setDefaultButton(again);
		box.setEscapeButton(back);
		box.exec();
		if(box.clickedButton() == discard) break;
		if(box.clickedButton() != again) return mWriting == 0;
	}
	return true;
}

QList<EntryModel::Item> MainWin::selectedFiles() const
{
	QList<EntryModel::Item> result;
	QList<int>				rows;

	const QModelIndexList selected = mList->selectionModel()->selectedIndexes();
	for(const QModelIndex &index : selected) rows << index.row();
	std::sort(rows.begin(), rows.end());
	for(int row : std::as_const(rows)) if(!mEntries->item(row).isFolder) result << mEntries->item(row);
	return result;
}

void MainWin::replaceFrames(const EntryRef &entry, const QList<qint64> &before, const QList<qint64> &keep, const QList<MediaPreview> &added, const std::function<void(const QString &)> &done)
{
	const auto outcome = std::make_shared<ThumbnailRecord::Outcome>(ThumbnailRecord::Changed);

	write([entry, before, keep, added, outcome](DataBase &db) {
		if(!db.beginTransaction()) return false;
		if(ThumbnailRecord::replaceFrames(&db, entry, before, keep, added, *outcome) && db.commit()) return true;
		db.rollback();
		return false;
	}, [this, entry, outcome, done](bool ok) {
		QString error;
		if(!ok)										error = tr("The catalog cannot be written.");
		else if(*outcome == ThumbnailRecord::Changed) error = tr("This film is not in the catalog any more as it was shown, it has been read again or removed. Please try again.");
		else if(*outcome == ThumbnailRecord::Nothing) error = tr("At least one picture has to stay.");
		if(error.isEmpty()) mEntries->thumbChanged(entry.id);
		done(error);
		if(entry.id == mDetail->entry()) entryChanged();
	});
}

void MainWin::removeFrames(DataBase::Id entry, const QList<qint64> &before, const QList<qint64> &keep, const std::function<void()> &done)
{
	const int row = mEntries->rowOf(entry);
	if(row < 0) return;
	const EntryRef film = mEntries->item(row).ref();

	if(AppSettings().value("askRemovePictures", true).toBool()) {
		QMessageBox box(QMessageBox::Question, tr("Remove picture"), tr("Remove %n picture(s) of this film from the catalog?", nullptr, static_cast<int>(before.size() - keep.size())), QMessageBox::Cancel, QApplication::activeWindow());
		box.setInformativeText(tr("The film itself is not changed. New pictures can only be read while its medium is connected."));
		QPushButton *remove = box.addButton(tr("Remove"), QMessageBox::AcceptRole);
		QCheckBox	*never	= new QCheckBox(tr("Do not ask again"));
		box.setCheckBox(never);
		box.setDefaultButton(remove);
		box.exec();
		if(box.clickedButton() != remove) {
			if(done) done();
			else	 entryChanged();
			return;
		}
		if(never->isChecked()) AppSettings().setValue("askRemovePictures", false);
	}

	replaceFrames(film, before, keep, {}, [this, done](const QString &error) {
		if(!error.isEmpty()) QMessageBox::critical(this, tr("Remove picture"), error);
		if(done) done();
	});
}

void MainWin::editFrames()
{
	const QModelIndex index = mList->currentIndex();
	if(!index.isValid() || (mReaders == nullptr) || (mDB == nullptr) || (mEntries->item(index.row()).type != FileType::GT_VIDEO)) return;

	const EntryModel::Item item = mEntries->item(index.row());
	FramesWin dialog(item.name, mDB->getSettings()->media(item.name, item.type), [this, item] { return originalPath(item, false); }, [this, item](const QList<qint64> &before, const QList<qint64> &keep, const QList<MediaPreview> &added, const FramesWin::DoneFunction &done) {
		replaceFrames(item.ref(), before, keep, added, done);
	}, this);

	const QPointer<FramesWin> window(&dialog);
	const auto				  frames = std::make_shared<QList<MediaPreview>>();
	write([item, frames](DataBase &db) {
		QSqlQuery query = db.newQuery();
		frames->clear();
		ThumbnailRecord::prepareFullSelectQueryByEntry(query, item.id);
		if(!query.exec()) return false;
		while(query.next()) {
			ThumbnailRecord record(&db);
			record.setFromQuery(query);
			if(record.getPreview().kind == MediaPreview::Frame) *frames << record.getPreview();
		}
		return !query.lastError().isValid();
	}, [window, frames](bool ok) {
		if(window == nullptr) return;
		if(ok) {
			window->setFrames(*frames);
			return;
		}
		QMessageBox::critical(window, window->windowTitle(), tr("The catalog cannot be reached. Is its drive connected?"));
		window->reject();
	});
	dialog.exec();
}

void MainWin::setEditMode(bool on)
{
	if(on) {
		QMessageBox box(QMessageBox::Warning, tr("Edit mode"), tr("From now on you can rename, copy and delete the original files on a connected medium, not only their entries in the catalog."), QMessageBox::Cancel, this);
		box.setInformativeText(tr("Thumbarium asks before it deletes anything. This stays on until you turn it off or quit."));
		QPushButton *yes = box.addButton(tr("Turn on"), QMessageBox::AcceptRole);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		if(box.clickedButton() != yes) {
			mEditMode->setChecked(false);
			return;
		}
	}
	mEditHint->setVisible(on);
	updateActions();
}

QList<OriginalJob::File> MainWin::selectedOriginals() const
{
	QList<OriginalJob::File> result;

	if(!mEditMode->isChecked() || !mActive.isEmpty()) return result;
	const QList<EntryModel::Item> items = selectedFiles();
	for(const EntryModel::Item &item : items) result << OriginalJob::File{item.ref(), item.size, item.modified};
	return result;
}

void MainWin::changeOriginals(OriginalJob::Action action, const QList<OriginalJob::File> &files, const QString &target, const std::function<void(const QList<OriginalJob::File> &)> &done)
{
	const int most = 12;		// lines in the message
	// what the user has just entered goes first, it is for the names of now
	if(!checkCatalog() || !finishWrites()) return;

	OriginalJob *job = new OriginalJob(mDB->file(), action, files, target);
	startJob(job, [this, job, action, done] {
		QStringList problems = job->problems();
		const QList<OriginalJob::File> left = job->withoutTrash();
		if(!problems.isEmpty()) {
			const qsizetype count = problems.size();
			for(QString &problem : problems) problem = plain(problem);
			if(count > most) problems = problems.mid(0, most) << tr("... and %1 more").arg(count - most);
			QMessageBox::warning(this, job->title(), tr("%n file(s) could not be changed:", nullptr, static_cast<int>(count)) + "\n\n" + problems.join('\n'));
		}
		if((action == OriginalJob::Copy) && (job->done() > 0)) statusBar()->showMessage(tr("%n file(s) copied", nullptr, job->done()), 8000);
		if(done && !left.isEmpty() && (job->result() == Job::Succeeded)) done(left);
	});
}

void MainWin::renameOriginal()
{
	const Hold hold(this);

	const QList<OriginalJob::File> files = selectedOriginals();
	if(files.size() != 1) return;

	const QString before = files.constFirst().ref.name;
	QInputDialog  dialog(this);
	dialog.setWindowTitle(tr("Rename original"));
	dialog.setLabelText(tr("New name of the original file:"));
	dialog.setTextValue(before);
	dialog.resize(480, dialog.sizeHint().height());
	QLineEdit	   *edit = dialog.findChild<QLineEdit *>();
	const qsizetype dot	 = before.lastIndexOf('.');
	if((edit != nullptr) && (dot > 0)) QTimer::singleShot(0, edit, [edit, dot] { edit->setSelection(0, static_cast<int>(dot)); });

	while(dialog.exec() == QDialog::Accepted) {
		const QString name	  = dialog.textValue();
		const QString problem = OriginalFile::originalProblem(name);
		if(name == before) return;
		if(!problem.isEmpty()) {
			QMessageBox::warning(this, dialog.windowTitle(), problem);
			continue;
		}
		if((FileType::suffix(name) != FileType::suffix(before))
		   && (QMessageBox::question(this, dialog.windowTitle(), tr("The new name has another file extension. Programs may no longer open the file, and it has to be read again. Rename it anyway?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)) continue;
		changeOriginals(OriginalJob::Rename, files, name);
		return;
	}
}

void MainWin::copyOriginals()
{
	const Hold hold(this);

	const QList<OriginalJob::File> files = selectedOriginals();
	if(files.isEmpty()) return;

	const QString folder = QFileDialog::getExistingDirectory(this, tr("Copy originals to"));
	if(!folder.isEmpty()) changeOriginals(OriginalJob::Copy, files, folder);
}

bool MainWin::confirmDelete(const QString &question, const QString &info, const QString &button, const QList<OriginalJob::File> &files, const QString &warning)
{
	const int	most = 10;
	QStringList names;
	for(const OriginalJob::File &file : files.mid(0, most)) names << plain(file.ref.name);
	if(files.size() > most) names << tr("... and %1 more").arg(files.size() - most);

	QMessageBox box(QMessageBox::Warning, tr("Delete originals"), question, QMessageBox::Cancel, this);
	box.setInformativeText(warning + names.join('\n') + "\n\n" + info);
	QPushButton *yes = box.addButton(button, QMessageBox::DestructiveRole);
	box.setDefaultButton(QMessageBox::Cancel);
	box.exec();
	return box.clickedButton() == yes;
}

void MainWin::deleteOriginals()
{
	const Hold hold(this);

	const QList<OriginalJob::File> files = selectedOriginals();
	if(files.isEmpty()) return;

	QSet<DataBase::Id> ids;
	for(const OriginalJob::File &file : files) ids << file.ref.id;
	QString warning;
	const QList<CopyCheck::File> copies = mEntries->isDuplicates() ? mEntries->copies(ids) : QList<CopyCheck::File>();
	if(!copies.isEmpty()) {
		// the list may be older than the catalog, and the catalog older than the disks
		struct State {
			std::atomic_bool  stopped = false;
			bool			  ok	  = false;
			CopyCheck::Result result;
		};
		const auto state = std::make_shared<State>();
		if(!Background::run(this, tr("Looking for the copies that stay ..."), [state, copies, file = mDB->file()] {
			DataBase db;
			db.setFile(file);
			state->ok = db.init() && db.open() && CopyCheck::run(&db, copies, state->result, [state] { return state->stopped.load(); });
		})) {
			state->stopped = true;
			return;
		}
		const auto list = [](const QStringList &files) {
			const int	most = 10;
			QStringList names;
			for(const QString &name : files.mid(0, most)) names << plain(name);
			if(files.size() > most) names << tr("... and %1 more").arg(files.size() - most);
			return "\n" + names.join('\n') + "\n\n";
		};
		const QStringList &lost = state->result.lost, &away = state->result.away;
		if(!state->ok)		 warning = tr("Attention: it could not be checked whether other copies stay.") + "\n\n";
		if(!lost.isEmpty()) warning += tr("Attention: no other copy that is certain and undamaged would be left of %n file(s):", nullptr, static_cast<int>(lost.size())) + list(lost);
		if(!away.isEmpty()) warning += tr("The other copies of %n file(s) are on media that are not connected:", nullptr, static_cast<int>(away.size())) + list(away);
	}
	if(!mActive.isEmpty() || !mEditMode->isChecked()) return;

	if(!confirmDelete(tr("Move %n original file(s) to the recycle bin?", nullptr, static_cast<int>(files.size())), tr("They also disappear from the catalog, with their previews and the details you entered."), tr("Move to recycle bin"), files, warning)) return;
	changeOriginals(OriginalJob::Trash, files, QString(), [this, warning](const QList<OriginalJob::File> &left) {
		if(!mActive.isEmpty()) return;
		if(!confirmDelete(tr("There is no recycle bin for %n file(s), or not enough room in it. Delete for good?", nullptr, static_cast<int>(left.size())), tr("There is no way to get them back."), tr("Delete for good"), left, warning)) return;
		if(mEditMode->isChecked()) changeOriginals(OriginalJob::Delete, left);
	});
}

// What people know about a file
void MainWin::editDetails()
{
	const QList<EntryModel::Item> files = selectedFiles();
	if(files.isEmpty() || (mReaders == nullptr) || (mDB == nullptr)) return;

	QStringList		fields;
	QList<EntryRef> refs;
	for(const EntryModel::Item &file : files) {
		refs << file.ref();
		if((refs.size() > 1) && (file.type == files.constFirst().type) && (FileType::suffix(file.name) == FileType::suffix(files.constFirst().name))) continue;
		const QStringList own = mDB->getSettings()->fields(file.name, file.type);
		for(const QString &field : own) if(!fields.contains(field)) fields << field;
	}

	const auto save = [this, refs](const QList<EntryMeta::Edit> &edits, const MetaWin::DoneFunction &done) {
		const auto skipped = std::make_shared<int>(0), damaged = std::make_shared<int>(0);
		write([refs, edits, skipped, damaged](DataBase &db) { return EntryMeta::write(&db, refs, edits, *skipped, damaged.get()); }, [this, refs, skipped, damaged, done](bool ok) {
			done(ok ? QString() : tr("The catalog cannot be written."));
			if(ok) mEntries->recount();
			if(ok && (*skipped > 0)) QMessageBox::warning(this, tr("Details"), tr("%n file(s) are no longer in the catalog as they were, nothing was written for them.", nullptr, *skipped));
			if(ok && (*damaged > 0)) QMessageBox::warning(this, tr("Details"), tr("%n file(s) have encrypted details that are damaged. They were left as they are, or the damaged ones would be lost for good.", nullptr, *damaged));
			for(const EntryRef &file : refs) if(file.id == mDetail->entry()) entryChanged();
		});
	};
	MetaWin						  dialog(fields, files.constFirst().name, static_cast<int>(files.size()), save, this);
	const QPointer<MetaWin>		  window(&dialog);
	const auto					  known = std::make_shared<QList<EntryMeta::Values>>(), read = std::make_shared<QList<EntryMeta::Values>>();
	// after everything that is still to be written
	write([refs, files, known, read](DataBase &db) {
		known->clear();
		read->clear();
		for(const EntryModel::Item &file : files) {
			EntryMeta::Values values;
			EntryDetail		  detail;
			if(!EntryMeta::load(&db, file.id, values)) return false;
			known->append(values);
			detail.load(&db, file.id);
			read->append(detail.values(file.type == FileType::GT_AUDIO));
		}
		return true;
	}, [window, known, read](bool ok) {
		if(window == nullptr) return;
		if(ok) {
			window->setFields(EntryMeta::common(*known), EntryMeta::common(*read));
		} else {
			QMessageBox::critical(window, window->windowTitle(), tr("The catalog cannot be reached. Is its drive connected?"));
			window->reject();
		}
	});
	dialog.exec();
}

void MainWin::showStatistics()
{
	if(mDB != nullptr) StatisticsWin(mDB->file(), FolderRecord::TopLevel, QString(), this).exec();
}

void MainWin::showMediumStatistics()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	if((mDB != nullptr) && (medium != FolderRecord::TopLevel)) StatisticsWin(mDB->file(), medium, name, this).exec();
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
QString MainWin::originalPath(EntryModel::Item item, bool folderOnly)
{
	const FolderTreePointer		   tree	 = mFolders->tree();		// another one may come while this waits
	const QList<FolderTree::Node> &nodes = tree->nodes();
	const DataBase::Id			   id	 = tree->medium(item.folder);
	const QString				   name	 = tree->path(id);
	QStringList					   path;

	if(!checkCatalog()) return QString();
	if(!folderOnly) path << item.name;
	for(int i = tree->find(item.folder); (i > 0) && (nodes.at(i).id != id); i = nodes.at(i).parent) path.prepend(nodes.at(i).name);

	if(!FolderListing::isReachable(path.join('/'))) {
		QMessageBox::information(this, tr("Open original"), tr("Windows cannot open files or folders whose names end with a dot"));
		return QString();
	}
	MediumRecord medium;
	if(!medium.load(mDB, id)) {
		// e.g. imported from CdCat
		QMessageBox::information(this, tr("Open original"), tr("The catalog does not know yet where \"%1\" is. Please use \"Refresh medium\" once and choose its folder.").arg(plain(name)));
		return QString();
	}
	struct Found {
		QList<MediumRecord::Place> places;
		QString					   certain, last, other;
	};
	const auto found = std::make_shared<Found>();
	if(!Background::run(this, tr("Looking for the medium ..."), [found, medium, path, folderOnly, size = item.size] {
		found->places = medium.locate(true);
		for(const MediumRecord::Place &place : std::as_const(found->places)) {
			found->last = path.isEmpty() ? place.path : FolderListing::filePath(place.path, path.join('/'));
			const QFileInfo info(found->last);
			if(!info.exists()) continue;
			// another volume may have a file of this name, too
			const bool certain = (found->places.size() == 1) && ((place.match == MediumRecord::Same) || folderOnly);
			if(certain || (!folderOnly && (info.size() == size))) {
				found->certain = found->last;
				return;
			}
			found->other = found->last;
		}
	})) return QString();
	if(found->places.isEmpty()) {
		QString text = tr("Please connect the medium \"%1\".").arg(plain(name));
		if(!medium.label.isEmpty()) text += "\n\n" + tr("Volume name: %1").arg(plain(medium.label));
		QMessageBox::information(this, tr("Open original"), text);
		return QString();
	}

	if(!found->certain.isEmpty()) return found->certain;
	if(!found->other.isEmpty()) {
		QMessageBox::information(this, tr("Open original"), tr("It is not certain that %1 belongs to the medium \"%2\". \"Refresh medium\" checks it.").arg(plain(QDir::toNativeSeparators(found->other)), plain(name)));
		return QString();
	}
	QMessageBox::information(this, tr("Open original"), tr("%1 no longer exists. \"Refresh medium\" brings the catalog up to date.").arg(plain(QDir::toNativeSeparators(found->last))));
	return QString();
}

void MainWin::openOriginal()
{
	const QModelIndex index = mList->currentIndex();

	// only media files: opening an unknown file could start a program
	if(!index.isValid() || mEntries->item(index.row()).isFolder || (mEntries->item(index.row()).type == FileType::GT_UNKNOWN)) return;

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

// Runs alone; "finished" is called after success or cancelling
bool MainWin::startJob(Job *job, const std::function<void()> &finished)
{
	if(!mActive.isEmpty()) {
		delete job;
		return false;
	}

	Active active;
	active.job		= job;
	active.finished = finished;
	run(active);
	return true;
}

void MainWin::run(const Active &active)
{
	Job		*job  = active.job;
	ScanJob *scan = qobject_cast<ScanJob *>(job);

	mActive << active;
	connect(job, &QThread::finished, this, [this, job] { jobFinished(job); });
	if(scan != nullptr) {
		scan->setPatient(true);
		scan->prefer(currentFolder());
		connect(scan, &ScanJob::entered, this, [this] {
			mNewNames = true;
			announceNews();
		});
		connect(scan, &ScanJob::stored, this, [this] {
			mNewContent = true;
			announceNews();
		});
	}
	const ScanOrder *order = mQueue->find(active.order);
	mJobBar->start(job, scan != nullptr, (order != nullptr) ? order->title() : QString());
	updateActions();
	job->start();
}

bool MainWin::isScanning() const
{
	return !mActive.isEmpty() && (qobject_cast<ScanJob *>(mActive.constFirst().job) != nullptr);
}

Job *MainWin::jobOf(quint64 order) const
{
	for(const Active &one : mActive) if((one.order == order) && (order != 0)) return one.job;
	return nullptr;
}

void MainWin::jobFinished(Job *job)
{
	Active done;
	for(qsizetype i = 0; i < mActive.size(); i++) {
		if(mActive.at(i).job != job) continue;
		done = mActive.takeAt(i);
		break;
	}
	if(done.job == nullptr) return;

	mJobBar->finish(job);
	if(mActive.isEmpty()) {
		mLive->stop();
		mLiveInterval = LiveInterval;
		mNewNames = mNewContent = false;
	}

	// one that is on its way may be too old
	mFoldersLoading = false;
	mFullReload		= true;
	loadFolders();
	loadFileTypes();
	loadUnfinished();
	// it may have begun before the names of films were read in another way
	if((mDB != nullptr) && !mDB->getSettings()->naming().isEmpty()) write([](DataBase &db) { return FilmRecord::fill(&db); }, [](bool) {});
	const bool told = orderFinished(done);
	updateActions();

	if(mCloseAfterJob) {
		job->deleteLater();
		if(mActive.isEmpty()) close();
		return;
	}
	const auto tell = [&] {
		updateOffer();
		if(job->result() == Job::Failed) {
			if(!told) QMessageBox::critical(this, job->title(), plain(job->errorText()));
		} else if(done.finished) {
			done.finished();
		}
	};
	if(done.order == 0) {		// it may ask for more, that belongs to it
		const Hold hold(this);
		tell();
	} else {
		startNext();
		tell();
	}
	job->deleteLater();
}

void MainWin::enqueue(const ScanOrder &order)
{
	ScanOrder wanted = order;

	if(const ScanOrder *known = mQueue->ofMedium(order.medium)) {
		if(known->state != ScanOrder::Paused) {
			showJobs();
			return;
		}
		// Another order for the same medium takes its place, but not what was chosen before
		wanted.threads	   = known->threads;
		wanted.drive	   = known->drive;
		wanted.retryFailed = wanted.retryFailed || (known->retryFailed && known->part.isEmpty());		// for a part it was only meant for that
		wanted.retryDamaged = wanted.retryDamaged || known->retryDamaged;
		if(wanted.part.isEmpty() && !known->part.files.isEmpty() && !known->contentOnly) {		// they were not compared yet
			wanted.part.add(known->part);
			wanted.contentOnly = false;
		}
		mQueue->remove(known->number);
	}
	for(const ScanOrder &known : mQueue->orders()) {
		if((order.medium != 0) || !known.isOpen() || (QDir::cleanPath(known.path) != QDir::cleanPath(order.path))) continue;
		if(!ScanJob::isSameVolume(known.volume, order.volume)) continue;		// another CD in the same drive
		const QString name = known.name;
		showJobs();
		QMessageBox::information(this, tr("Add medium"), tr("This folder is already in the list of jobs, as \"%1\".").arg(plain(name)));
		return;
	}
	mQueue->add(wanted);
	startNext();
	if(mQueue->count(ScanOrder::Waiting) + mQueue->count(ScanOrder::Running) > 1) showJobs();		// one alone is seen in the status bar
}

// All that can run now: on different drives, and not too many
void MainWin::startNext()
{
	if((mHolds > 0) || mCloseAfterJob || (mDB == nullptr)) return;
	if(std::any_of(mActive.cbegin(), mActive.cend(), [](const Active &one) { return one.order == 0; })) return;

	const QList<ScanOrder> orders = mQueue->orders();		// it changes meanwhile
	bool				   search = false;
	for(const ScanOrder &order : orders) {
		if(order.state != ScanOrder::Waiting) continue;
		if(order.disks.isEmpty()) {
			if(order.missing) search = true;
			else			  findDisks(order);
			continue;
		}
		int	 running = 0;
		bool free	 = true;
		for(const Active &one : std::as_const(mActive)) {
			if(one.away) continue;
			running++;
			free = free && !Drive::isShared(one.disks, order.disks);
		}
		if(running >= JobsWin::parallel()) break;
		if(free) startOrder(order);
	}
	if(search && !mLookAgain->isActive()) {
		mLookAgain->start(3000);
		for(const ScanOrder &order : orders) if((order.state == ScanOrder::Waiting) && order.missing) findDisks(order);
	}
}

// In the background, a server that is gone answers only after a minute
void MainWin::findDisks(const ScanOrder &order)
{
	struct Found {
		QString		path;
		QString		seen;
		QStringList disks;
	};
	const quint64 number = order.number;
	if(mLooking.contains(number)) return;
	mLooking << number;

	const auto found = std::make_shared<Found>();
	found->seen = mSeen.value(number);
	QThread *thread = QThread::create([found, path = order.path, volume = order.volume] {
		found->path = ScanJob::findMedium(path, volume, found->seen);
		if(!found->path.isEmpty()) found->disks = Drive::disks(found->path);
	});
	connect(thread, &QThread::finished, this, [this, found, number] {
		mLooking.remove(number);
		if(found->path.isEmpty()) mSeen.insert(number, found->seen);
		else					  mSeen.remove(number);
		const ScanOrder *known = mQueue->find(number);
		if((known == nullptr) || (known->state != ScanOrder::Waiting)) return;
		const bool missing = found->path.isEmpty();
		if(!missing || !known->missing) {
			mQueue->change(number, [found, missing](ScanOrder &changed) {
				changed.missing = missing;
				changed.disks	= found->disks;
				if(!missing) changed.path = found->path;
			});
			if(missing) showJobs();		// there it says what is needed
		}
		startNext();
	});
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();
}

void MainWin::shareProcessor()
{
	const auto reading = std::count_if(mActive.cbegin(), mActive.cend(), [](const Active &one) { return !one.away; });

	for(const Active &one : std::as_const(mActive)) if(ScanJob *job = qobject_cast<ScanJob *>(one.job)) job->setShare(static_cast<int>(reading));
}

// A dialog keeps the window alive, so another job could ask in the middle of it
void MainWin::askNext()
{
	if(mAsking) return;

	mAsking = true;
	while(!mQuestions.isEmpty()) {
		const Question question = mQuestions.takeFirst();
		if(question.isWanted()) question.ask();
	}
	mAsking = false;
}

// After a crash a new medium may be in the catalog already, but its order does not know
// it yet. It would be taken for another one with the same name.
void MainWin::findEntered()
{
	const QList<ScanOrder> orders = mQueue->orders();		// it changes meanwhile

	for(const ScanOrder &order : orders) {
		if((order.medium != 0) || order.token.isEmpty() || (order.state == ScanOrder::Running)) continue;
		QSqlQuery query = mDB->newQuery();
		query.prepare("SELECT id, name FROM Folder WHERE parent IS NULL AND token = ?");
		query.addBindValue(order.token);
		if(!query.exec() || !query.next()) continue;
		const DataBase::Id medium = query.value(0).toLongLong();
		const QString	   name	  = query.value(1).toString();
		query.finish();
		if(mQueue->ofMedium(medium) != nullptr) continue;
		mQueue->change(order.number, [medium, name](ScanOrder &changed) {
			changed.medium = medium;
			changed.name   = name;
		});
	}
}

// Folders without access: if only a part was compared, nothing is new about the others
static QStringList unreadableNow(const ScanJob &job, const QStringList &unreadable)
{
	if(!job.isPart()) return unreadable;

	QStringList result = ScanReport::folders(job.token());
	result.removeIf([&job](const QString &folder) {
		return job.wasListed(folder) || std::any_of(job.partFolders().cbegin(), job.partFolders().cend(), [&folder](const QString &part) { return (folder == part) || folder.startsWith(part + '/'); });
	});
	for(const QString &folder : unreadable) if(!result.contains(folder)) result << folder;
	return result;
}

void MainWin::startOrder(const ScanOrder &order)
{
	const quint64	number = order.number;
	const QString	name   = order.name;
	const auto		called = [this, number, name] {		// by now
		const ScanOrder *known = mQueue->find(number);
		return (known != nullptr) ? known->name : name;
	};
	const QString	token  = order.token.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : order.token;
	ScanJob		   *job	   = nullptr;
	const auto		choose = std::make_shared<bool>(false);		// the user wants another folder than this
	if(order.medium == 0) {
		job = new ScanJob(mDB->file(), order.path, name, order.type);
		job->setSelection(order.selection);
		job->setNewToken(token);
	} else {
		const auto cancelled = std::make_shared<const Job *>(nullptr);		// the job below
		// Not a blocking connection: if the window goes away, nobody answers
		const auto ask = [this, cancelled](auto question, auto none) {
			struct Answer {
				QSemaphore	   ready;
				decltype(none) value;
			};
			const auto answer = std::make_shared<Answer>();
			answer->value	  = none;
			const auto wanted = std::make_shared<std::atomic<bool>>(true);
			QMetaObject::invokeMethod(this, [this, question, answer, wanted] {
				mQuestions << Question{[question, answer] {
					answer->value = question();
					answer->ready.release();
				}, [wanted] { return wanted->load(); }};
				askNext();
			}, Qt::QueuedConnection);
			while(!answer->ready.tryAcquire(1, 100)) {
				if(*cancelled && (*cancelled)->isCancelled()) {
					*wanted = false;
					return none;
				}
			}
			return answer->value;
		};
		const ScanJob::ConfirmFunction confirm = [this, ask, called, choose, part = !order.part.isEmpty()](const ScanJob::Summary &summary) {
			return ask([this, called, summary, choose, part] { return confirmRefresh(called(), summary, part, *choose); }, ScanJob::Cancel);
		};
		job		   = new ScanJob(mDB->file(), order.path, order.medium, confirm);
		*cancelled = job;
		job->setLostMark([this, ask, called](bool other) { return ask([this, called, other] { return askLostMark(called(), other); }, ScanJob::StopRefresh); });
		job->setToken(order.token, name);
		job->setPart(order.part);
	}
	job->setExpected(order.volume);
	job->setAnyVolume(order.anyVolume);
	job->setRetryFailed(order.retryFailed);
	job->setRetryDamaged(order.retryDamaged);
	job->setContentOnly(order.contentOnly);
	job->setThreads(order.threads);
	job->setDrive(order.drive);
	DriveBox::remember(token, order.drive);
	// from now on it can be continued, even after a crash
	connect(job, &ScanJob::entered, this, [this, job, number] {
		const ScanOrder *known = mQueue->find(number);
		if((known == nullptr) || (known->medium != 0) || (job->medium() == 0)) return;
		mQueue->change(number, [job](ScanOrder &changed) {
			changed.medium = job->medium();
			changed.token  = job->token();
		});
	});

	connect(job, &ScanJob::mediumPlaced, this, [this, number](const QString &path, const MediumRecord &volume) {
		mQueue->change(number, [&](ScanOrder &changed) {
			changed.path   = path;
			changed.volume = volume;
		});
	});
	connect(job, &ScanJob::mediumAway, this, [this, job](bool away, const QStringList &disks) {
		for(Active &one : mActive) {
			if(one.job != job) continue;
			one.away = away;
			if(!away) one.disks = disks;
		}
		shareProcessor();
		startNext();		// another one may use the drive
	});

	mQueue->change(number, [isNew = (order.medium == 0), token](ScanOrder &changed) {
		if(isNew) changed.token = token;		// remembered before it is in the catalog
		changed.state = ScanOrder::Running;
		changed.text.clear();
		changed.item.clear();
		changed.details.clear();
		changed.fraction = -1.0;
	});
	const bool isNew = (order.medium == 0);
	// reading may take days after this, and nobody would know of them if it does not get to its end
	connect(job, &ScanJob::compared, this, [job](const QStringList &unreadable) {
		ScanReport::setFolders(job->token(), unreadableNow(*job, unreadable));
		if(!unreadable.isEmpty()) ScanReport::setUnseen(job->token(), true);
	});
	Active	   active;
	active.job		= job;
	active.order	= number;
	active.disks	= order.disks;
	active.finished = [this, job, number, called, isNew, choose, medium = order.medium, retry = order.retryFailed, part = order.part] {
		const ScanOrder *done	 = mQueue->find(number);		// also what was found before it was paused
		if(mCloseAfterJob) return;
		if((job->result() == Job::Succeeded) && ((((done != nullptr) ? done->failed : job->failedFiles()) > 0) || ScanReport::isUnseen(job->token()) || ((mUnreadableWin != nullptr) && mUnreadableWin->isVisible()))) {
			showUnreadable(job->medium(), called(), job->token(), false);
		}
		if(!isNew) {
			if(*choose) QTimer::singleShot(0, this, [this, medium, name = called(), retry, part] { refresh(medium, name, retry, true, false, part); });
			if(job->result() != Job::Cancelled) statusBar()->showMessage(resultText(*job, false, 0), 15000);
			return;
		}
		if(job->result() == Job::Cancelled) return;		// the status bar offers to continue
		statusBar()->showMessage(resultText(*job, true, job->failedFiles()).section('\n', 0, 0), 10000);
	};
	run(active);
	shareProcessor();
}

// Several jobs or an open list: nobody has to confirm each result there
bool MainWin::isListed() const
{
	return ((mJobsWin != nullptr) && mJobsWin->isVisible()) || (mQueue->count(ScanOrder::Waiting) + mQueue->count(ScanOrder::Running) > 0);
}

QString MainWin::resultText(const ScanJob &job, bool isNew, int failed) const
{
	const auto &summary = job.summary();

	if(!isNew) {
		const QString result = tr("Refreshed: %1 new, %2 changed, %3 missing, %4 unreadable").arg(summary.added).arg(summary.changed).arg(summary.missing).arg(job.failedFiles());
		return (summary.again > 0) ? result + ", " + tr("%n unchanged read again", nullptr, summary.again) : result;
	}
	QString text = tr("The medium has been read.");
	if(failed > 0) text += "\n\n" + tr("%n file(s) could not be read. The filter \"Unreadable files\" shows them.", nullptr, failed);
	if(!summary.unreadable.isEmpty()) text += "\n\n" + tr("Folders without access:") + "\n" + summary.unreadable.mid(0, 10).join('\n');
	return text;
}

bool MainWin::orderFinished(const Active &active)
{
	const quint64	 number = active.order;
	const ScanJob	*job	= qobject_cast<ScanJob *>(active.job);
	const ScanOrder *order	= mQueue->find(number);

	shareProcessor();
	if((number == 0) || (job == nullptr) || (order == nullptr)) return false;

	const bool isNew = (order->type != FolderRecord::FR_UNKNOWN);
	if((job->result() == Job::Cancelled) && !job->isCancelled()) {		// by the answer to a question
		mQueue->remove(number);
		return true;
	}
	// or it would be offered to be continued until the catalog was looked through again
	if((job->result() == Job::Succeeded) && !job->isPart()) mUnfinished.removeIf([job](const Unfinished &medium) { return medium.medium == job->medium(); });
	// Remembered until somebody has seen it. What was found before a pause or before the
	// program ended is only in the catalog: after the first time it is looked for there.
	if(job->isCompared()) ScanReport::setFolders(job->token(), unreadableNow(*job, job->summary().unreadable));
	if((job->result() != Job::Cancelled) && (isNew || order->contentOnly || (order->failed + job->failedFiles() > 0) || !(job->isPart() ? job->summary().unreadable : ScanReport::folders(job->token())).isEmpty())) ScanReport::setUnseen(job->token(), true);
	mQueue->change(number, [&](ScanOrder &changed) {
		changed.disks.clear();
		changed.failed = qMax(0, changed.failed - job->retriedFiles()) + job->failedFiles();		// nobody is counted twice
		if(job->medium() != 0) {
			changed.medium = job->medium();
			changed.token  = job->token();
		}
		if(job->isListed()) {		// it need not be compared once more
			changed.contentOnly = true;
			changed.anyVolume	= false;
		}
		changed.state = (job->result() == Job::Succeeded) ? ScanOrder::Done : (job->result() == Job::Failed) ? ScanOrder::Failed : ScanOrder::Paused;
		changed.text  = (job->result() == Job::Succeeded) ? resultText(*job, isNew, changed.failed) : (job->result() == Job::Failed) ? job->errorText() : QString();
	});
	if((job->result() != Job::Failed) || mCloseAfterJob || !isListed()) return false;
	showJobs();
	return true;
}

void MainWin::pauseOrder(quint64 number)
{
	if(number == 0) {
		mQueue->setAll(ScanOrder::Waiting, ScanOrder::Paused);
		if(isScanning()) mJobBar->cancelJob();
		return;
	}
	if(Job *job = jobOf(number)) {
		mJobBar->cancelJob(job);
		return;
	}
	const ScanOrder *order = mQueue->find(number);
	if((order != nullptr) && (order->state == ScanOrder::Waiting)) mQueue->change(number, [](ScanOrder &changed) { changed.state = ScanOrder::Paused; });
}

void MainWin::continueOrder(quint64 number)
{
	findEntered();
	const ScanOrder *order = mQueue->find(number);

	if(number == 0) {
		mQueue->setAll(ScanOrder::Paused, ScanOrder::Waiting);
	} else if((order != nullptr) && ((order->state == ScanOrder::Paused) || (order->state == ScanOrder::Failed))) {
		const ScanOrder *other = mQueue->ofMedium(order->medium);
		if((other != nullptr) && (other->number != number)) return;		// there is a newer one
		mQueue->change(number, [](ScanOrder &changed) {
			changed.state	= ScanOrder::Waiting;
			changed.missing = false;
			changed.disks.clear();
		});
	}
	startNext();
}

void MainWin::showJobs()
{
	if(mDB == nullptr) return;
	if(mJobsWin == nullptr) {
		mJobsWin = new JobsWin(mQueue, this);
		mJobsWin->setObjectName("jobsWindow");
		connect(mJobsWin, &JobsWin::pauseRequested, this, &MainWin::pauseOrder);
		connect(mJobsWin, &JobsWin::continueRequested, this, &MainWin::continueOrder);
		connect(mJobsWin, &JobsWin::unreadableRequested, this, [this](quint64 number) {
			const ScanOrder *order = mQueue->find(number);
			if((order != nullptr) && (order->medium != 0)) showUnreadable(order->medium, order->name, order->token, true);
		});
		connect(mJobsWin, &JobsWin::parallelChanged, this, &MainWin::startNext);
		connect(mJobsWin, &JobsWin::threadsChanged, this, [this](quint64 number, int threads) {
			mQueue->change(number, [threads](ScanOrder &changed) { changed.threads = threads; });
			if(ScanJob *job = qobject_cast<ScanJob *>(jobOf(number))) job->setThreads(threads);
		});
		connect(mJobsWin, &JobsWin::driveChanged, this, [this](quint64 number, Drive::Kind kind) {
			mQueue->change(number, [kind](ScanOrder &changed) { changed.drive = kind; });
			if(const ScanOrder *order = mQueue->find(number)) DriveBox::remember(order->token, kind);
		});
	}
	mJobsWin->show();
	mJobsWin->raise();
}

void MainWin::closeEvent(QCloseEvent *event)
{
	const Hold hold(this);

	if(!isEnabled()) {		// the catalog is being encrypted
		event->ignore();
		return;
	}
	if(!mActive.isEmpty() && !mCloseAfterJob
	   && (QMessageBox::question(this, mActive.constFirst().job->title(), tr("This is still running. Cancel it and quit?")) != QMessageBox::Yes)) {
		event->ignore();
		return;
	}
	// it may have finished while the question was open
	if(!mActive.isEmpty()) {
		event->ignore();
		mCloseAfterJob = true;
		mQueue->setAll(ScanOrder::Waiting, ScanOrder::Paused);		// they are remembered
		mJobBar->cancelJob();		// closes when it is done
		return;
	}

	if(!finishWrites()) {
		mCloseAfterJob = false;		// the user wants to stay
		event->ignore();
		return;
	}

	AppSettings settings;
	settings.setValue("geometry", saveGeometry());
	settings.setValue("splitter", mSplitter->saveState());
	settings.setValue("thumbSize", mSize->value());
	settings.setValue("sort", mSort->currentIndex());
	settings.setValue("descending", mDescending->isChecked());
	settings.setValue("showTags", mShowTags->isChecked());
	settings.setValue("keepTogether", mTogether->isChecked());
	settings.setValue("enlargePreview", mEnlarge->isChecked());
	if(mJobsWin != nullptr) mJobsWin->close();
	if(mUnreadableWin != nullptr) {
		disconnect(mUnreadableWin, &UnreadableWin::seen, this, nullptr);		// not closed by the user
		mUnreadableWin->close();
	}
	mQueue->setAll(ScanOrder::Waiting, ScanOrder::Paused);		// nothing starts any more, they are remembered
	event->accept();
}

void MainWin::addMedium()
{
	if(!checkCatalog()) return;
	ScanWin dialog(mDB, this, mQueue->newNames());
	if(!dialog.exec()) return;

	ScanOrder order;
	order.name		= dialog.name();
	order.path		= dialog.path();
	order.type		= dialog.type();
	order.drive		= dialog.drive();
	order.selection = dialog.ownSelection();
	if(!lookAt(order)) return;
	enqueue(order);
}

// What is there now, so that nothing else is taken for it later
bool MainWin::lookAt(ScanOrder &order)
{
	const auto	  found  = std::make_shared<std::pair<MediumRecord, QStringList>>();
	MediumRecord  record;
	const bool	  known	   = (order.medium != 0) && record.load(mDB, order.medium);
	const QString markName = (known && !record.markName.isEmpty()) ? record.markName : mDB->getSettings()->markName();

	if(!Background::run(this, tr("Looking at the drive ..."), [found, path = order.path, markName] { *found = {MediumRecord::fromPath(path, markName), Drive::disks(path)}; })) return false;
	order.volume = found->first;
	order.disks	 = found->second;
	return true;
}

// Runs in the main thread while the job waits for the answer
ScanJob::Decision MainWin::confirmRefresh(const QString &name, const ScanJob::Summary &summary, bool part, bool &chooseFolder)
{
	if(mCloseAfterJob) return ScanJob::Cancel;

	if(summary.doubtful) {
		const QLocale locale;
		QMessageBox	  box(QMessageBox::Warning, tr("Refresh medium"), ((summary.recognized * 2LL < summary.known) ? tr("This is probably not the medium \"%1\".") : tr("Is this really the medium \"%1\"?")).arg(plain(name)), QMessageBox::Cancel, this);
		box.setInformativeText((part ? tr("Of the %1 files to be refreshed, %2 are here unchanged. %3 are different, %4 are missing, %5 are new. Nothing has been changed yet.") : tr("Of its %1 files in the catalog, %2 are here unchanged. %3 are different, %4 are missing, %5 are new. Nothing has been changed yet."))
								   .arg(locale.toString(summary.known), locale.toString(summary.recognized), locale.toString(summary.changed), locale.toString(summary.missing), locale.toString(summary.added)));
		QPushButton *choose = part ? nullptr : box.addButton(tr("Choose folder ..."), QMessageBox::ActionRole);
		QPushButton *proceed = box.addButton(tr("Refresh all the same"), QMessageBox::DestructiveRole);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		chooseFolder = (choose != nullptr) && (box.clickedButton() == choose);
		if((box.clickedButton() != proceed) || mCloseAfterJob) return ScanJob::Cancel;
	}

	QStringList lines = {tr("Medium \"%1\"").arg(plain(name)), QString(), tr("New files: %1").arg(summary.added), tr("Changed files: %1").arg(summary.changed), tr("Missing files: %1").arg(summary.missing)};
	if(summary.unfinished > 0) lines << tr("Not read yet: %1").arg(summary.unfinished);
	if(!summary.unreadable.isEmpty()) lines << tr("Folders without access (stay as they are): %1").arg(summary.unreadable.size());

	if((summary.missing == 0) && summary.unreadable.isEmpty()) return confirmUnwanted(name, summary.unwanted, ScanJob::KeepMissing);		// nothing to decide here

	QMessageBox box(QMessageBox::Question, tr("Refresh medium"), lines.join('\n'), QMessageBox::NoButton, this);
	if(summary.missing > 0) box.setInformativeText(tr("Remove the missing files from the catalog? Their previews and the details you entered are lost then.")
												   + (part ? "\n\n" + tr("Only what you chose was compared. Files that were moved to another folder are missing here, too.") : QString()));
	QPushButton *remove = (summary.missing > 0) ? box.addButton(tr("Remove missing"), QMessageBox::DestructiveRole) : nullptr;
	QPushButton *keep	= box.addButton((summary.missing > 0) ? tr("Keep missing") : tr("Continue"), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(keep);
	if(!summary.unreadable.isEmpty()) box.setDetailedText(summary.unreadable.join('\n'));
	box.exec();

	if((remove != nullptr) && (box.clickedButton() == remove)) return confirmUnwanted(name, summary.unwanted, ScanJob::RemoveMissing);
	return (box.clickedButton() == keep) ? confirmUnwanted(name, summary.unwanted, ScanJob::KeepMissing) : ScanJob::Cancel;
}

// Files in the catalog whose type is no longer chosen; "decision" is about the missing ones
ScanJob::Decision MainWin::confirmUnwanted(const QString &name, int files, ScanJob::Decision decision)
{
	if(files == 0) return decision;
	if(mCloseAfterJob) return ScanJob::Cancel;

	QMessageBox box(QMessageBox::Question, tr("Refresh medium"), tr("Medium \"%1\"").arg(plain(name)) + "\n\n" + tr("%n file(s) in the catalog are of types that are no longer chosen.", nullptr, files), QMessageBox::NoButton, this);
	box.setInformativeText(tr("Remove them from the catalog? Their previews and the details you entered are lost then. The files on the medium itself are not touched. If they stay, they are not read any more."));
	QPushButton *remove = box.addButton(tr("Remove from catalog"), QMessageBox::DestructiveRole);
	QPushButton *keep	= box.addButton(tr("Keep"), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(keep);
	box.exec();

	if(box.clickedButton() == keep) return decision;
	if(box.clickedButton() != remove) return ScanJob::Cancel;
	return (decision == ScanJob::RemoveMissing) ? ScanJob::RemoveBoth : ScanJob::RemoveUnwanted;
}

void MainWin::refreshMedium()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	refresh(medium, name, false);
}

void MainWin::refreshFolder()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name), folder = currentFolder();
	const auto		  &nodes  = mFolders->tree()->nodes();
	const int		   node	  = mFolders->tree()->find(folder);

	if((node <= 0) || (folder == medium)) return;
	refresh(medium, name, false, false, false, ScanPart{{EntryRef{folder, nodes.at(nodes.at(node).parent).id, nodes.at(node).name}}, {}});
}

// A search or a list of duplicates shows files of several media
void MainWin::refreshSelected()
{
	const Hold				hold(this);
	const FolderTreePointer tree = mFolders->tree();
	const int				most = 5000;		// they are remembered in the settings until they are done
	QMap<DataBase::Id, ScanPart> parts;
	QSet<DataBase::Id>		whole;
	int						files = 0;

	const QModelIndexList selected = mList->selectionModel()->selectedIndexes();
	for(const QModelIndex &index : selected) {
		const EntryModel::Item &item   = mEntries->item(index.row());
		const DataBase::Id		folder = item.isFolder ? item.id : item.folder, medium = tree->medium(folder);
		const int				node   = tree->find(folder);
		if((medium == FolderRecord::TopLevel) || (node <= 0)) continue;
		if(!item.isFolder) {
			parts[medium].files << item.ref();
			files++;
		} else if(folder == medium) {
			whole << medium;
		} else {
			parts[medium].folders << EntryRef{folder, tree->nodes().at(tree->nodes().at(node).parent).id, tree->nodes().at(node).name};
		}
	}
	if(files > most) {
		QMessageBox::information(this, tr("Refresh medium"), tr("These are more than %1 files. Please refresh their folder or the whole medium.").arg(QLocale().toString(most)));
		return;
	}
	for(DataBase::Id medium : std::as_const(whole)) parts[medium].add(ScanPart());		// and the selected files of it again
	for(auto it = parts.cbegin(); it != parts.cend(); ++it) refresh(it.key(), tree->path(it.key()), false, false, false, it.value());
}

// The selected medium, or else one that is there
void MainWin::continueReading()
{
	if(mQueue->count(ScanOrder::Paused) > 0) {
		continueOrder(0);
		if(mQueue->count(ScanOrder::Waiting) + mQueue->count(ScanOrder::Running) > 1) showJobs();
		return;
	}
	const QList<Unfinished> media	= openMedia();
	if(media.isEmpty()) return;

	const DataBase::Id		current = currentMedium();
	Unfinished				chosen	= media.constFirst();
	bool					found	= (media.size() == 1);
	for(const Unfinished &medium : media) {
		if(medium.medium != current) continue;
		chosen = medium;
		found  = true;
	}
	if(!found) {
		// one that is connected
		if(!checkCatalog()) return;
		QList<MediumRecord> records;
		for(const Unfinished &medium : media) {
			MediumRecord record;
			record.load(mDB, medium.medium);
			records << record;
		}
		const auto first = std::make_shared<int>(0);
		if(!Background::run(this, tr("Looking for the medium ..."), [first, records] {
			for(int i = 0; i < records.size(); i++) {
				if(records.at(i).locate().size() != 1) continue;
				*first = i;
				return;
			}
		})) return;
		chosen = media.at(*first);
	}
	refresh(chosen.medium, mFolders->tree()->path(chosen.medium), false, false, !chosen.names);
}

void MainWin::retryFailed()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	refresh(medium, name, true);
}

void MainWin::showMediumUnreadable()
{
	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	if(medium != FolderRecord::TopLevel) showUnreadable(medium, name, mFolders->tree()->token(medium), true);
}

// Not a dialog that has to be closed first: other media may still be read
void MainWin::showUnreadable(DataBase::Id medium, const QString &name, const QString &token, bool asked)
{
	if(mReaders == nullptr) return;
	if(asked) openUnreadable(medium, name, token, true);

	mReaders->slow.add([this, medium, name, token, asked](const CatalogReader::Reading &reading) {
		UnreadableWin::Files files;
		if(!UnreadableWin::load(reading.db, medium, files)) return false;
		reading.deliver([this, medium, name, token, asked, files] {
			const QStringList folders = ScanReport::folders(token);
			if(files.files.isEmpty() && folders.isEmpty()) {		// all may have been read after all
				if(ScanReport::isReadable(token)) ScanReport::setUnseen(token, false);
			} else if(!asked) openUnreadable(medium, name, token, false);
			if(mUnreadableWin != nullptr) mUnreadableWin->setFiles(medium, files, folders);
		});
		return true;
	}, [this, medium, name, token, asked] {
		if(!asked) openUnreadable(medium, name, token, false);
		if(mUnreadableWin != nullptr) mUnreadableWin->setFailed(medium);
	});
}

// Somebody closed the program, or the computer was started again, before anybody looked
void MainWin::showUnseen()
{
	const QStringList tokens = ScanReport::unseen();
	if(tokens.isEmpty() || (mReaders == nullptr)) return;

	mReaders->slow.add([this, tokens](const CatalogReader::Reading &reading) {
		struct Found {
			DataBase::Id medium;
			QString		 name, token;
		};
		QList<Found> media;
		QSqlQuery	 query = reading.db.newQuery();
		if(!query.exec("SELECT f.id, f.name, f.token FROM Medium m JOIN Folder f ON f.id = m.folder")) return false;
		while(query.next()) if(tokens.contains(query.value(2).toString())) media << Found{query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toString()};
		if(query.lastError().isValid()) return false;
		reading.deliver([this, media] { for(const Found &one : media) showUnreadable(one.medium, one.name, one.token, false); });
		return true;
	});
}

void MainWin::openUnreadable(DataBase::Id medium, const QString &name, const QString &token, bool asked)
{
	if(mUnreadableWin == nullptr) {
		mUnreadableWin = new UnreadableWin(this);
		mUnreadableWin->setObjectName("unreadableWindow");
		connect(mUnreadableWin, &UnreadableWin::seen, this, [](const QStringList &tokens) { for(const QString &token : tokens) ScanReport::setUnseen(token, false); });
	}
	if(!mUnreadableWin->isVisible() || asked) mUnreadableWin->clear();
	mUnreadableWin->add(medium, name, token, ScanReport::folders(token));

	// it must not take away the keyboard while somebody types
	mUnreadableWin->setAttribute(Qt::WA_ShowWithoutActivating, !asked);
	mUnreadableWin->show();
	mUnreadableWin->raise();
	if(asked) mUnreadableWin->activateWindow();
}

// The medium is given: the selection may be another one by the time it asks again
void MainWin::refresh(DataBase::Id medium, const QString &name, bool retryFailed, bool chooseFolder, bool contentOnly, const ScanPart &part)
{
	MediumRecord record;
	QString		 path;
	bool		 anyVolume = false;
	bool		 several   = false;

	if((medium == FolderRecord::TopLevel) || (!mActive.isEmpty() && !isScanning()) || !checkCatalog()) return;

	// it would take the place of the other one, and what that has not done yet
	if(const ScanOrder *known = mQueue->ofMedium(medium); (known != nullptr) && (known->state == ScanOrder::Paused) && !part.isEmpty()) {
		QMessageBox::information(this, tr("Refresh medium"), tr("There is a paused job for the medium \"%1\". Please continue it, or remove it from the list, before you refresh a part of the medium.").arg(plain(name)));
		showJobs();
		return;
	}
	if(const ScanOrder *known = mQueue->ofMedium(medium); (known != nullptr) && (known->state != ScanOrder::Paused)) {
		const bool whole = known->part.isEmpty();
		if(known->state == ScanOrder::Waiting) {
			// what was asked for last is done as well
			mQueue->change(known->number, [retryFailed, contentOnly, part](ScanOrder &changed) {
				changed.part.add(part);
				changed.retryFailed = changed.retryFailed || retryFailed;
				changed.retryDamaged = changed.retryDamaged || !contentOnly;
				changed.contentOnly = changed.contentOnly && contentOnly;
			});
		}
		if((known->state == ScanOrder::Waiting) && whole && !part.isEmpty()) statusBar()->showMessage(tr("The whole medium is already waiting to be refreshed, that includes this part."), 10000);
		else if((known->state == ScanOrder::Running) && (retryFailed || !part.isEmpty())) statusBar()->showMessage(tr("This medium is being read just now. Please try again when it is done."), 10000);
		showJobs();		// it is there already
		return;
	}

	const bool known = !chooseFolder && record.load(mDB, medium);
	if(!known && !part.isEmpty()) {
		QMessageBox::information(this, tr("Refresh medium"), tr("The catalog does not know yet where the medium \"%1\" is. Please refresh all of it once, then this is possible for its parts as well.").arg(plain(name)));
		return;
	}
	if(known) {
		const auto places = std::make_shared<QList<MediumRecord::Place>>();
		if(!Background::run(this, tr("Looking for the medium ..."), [places, record] { *places = record.locateOnce(); })) return;
		several = (places->size() > 1);
		if(places->size() == 1) path = places->constFirst().path;
	}

	if(path.isEmpty()) {
		QMessageBox box(QMessageBox::Question, tr("Refresh medium"), (several ? tr("Several connected drives could be the medium \"%1\".") : tr("The medium \"%1\" is not connected.")).arg(plain(name)), QMessageBox::Cancel, this);
		box.setInformativeText(several ? tr("Please choose its folder, or disconnect the others and try again.")
									   : tr("Please connect it and try again. If the files have moved, or if this computer does not recognize the medium, choose its folder."));
		if(!part.isEmpty()) box.setInformativeText(several ? tr("Please disconnect the others and try again, or refresh the whole medium and choose its folder there.")
														   : tr("Please connect it and try again. If the files have moved, or if this computer does not recognize the medium, refresh the whole medium and choose its folder there."));
		QPushButton *retry	= box.addButton(tr("Try again"), QMessageBox::AcceptRole);
		QPushButton *choose = part.isEmpty() ? box.addButton(tr("Choose folder ..."), QMessageBox::ActionRole) : nullptr;		// for the whole medium, once
		if(!chooseFolder) box.exec();
		if(!chooseFolder && (box.clickedButton() == retry)) {
			QTimer::singleShot(0, this, [this, medium, name, retryFailed, contentOnly, part] { refresh(medium, name, retryFailed, false, contentOnly, part); });
			return;
		}
		if(!chooseFolder && ((choose == nullptr) || (box.clickedButton() != choose))) return;

		path = QFileDialog::getExistingDirectory(this, tr("New place of \"%1\"").arg(name));
		if(path.isEmpty()) return;
		anyVolume = true;
	}

	ScanOrder order;
	order.name		  = name;
	order.path		  = path;
	order.medium	  = medium;
	order.part		  = part;
	order.anyVolume	  = anyVolume;
	order.retryFailed = retryFailed;
	order.retryDamaged = !contentOnly;		// kept if it is paused before it gets to them
	order.contentOnly = contentOnly;
	QSqlQuery query = mDB->newQuery();
	query.prepare("SELECT token FROM Folder WHERE id = ?");
	query.addBindValue(medium);
	if(query.exec() && query.next()) order.token = query.value(0).toString();
	query.finish();
	// the number may belong to another medium by now, the one that is shown is meant
	if(!mFolders->tree()->token(medium).isEmpty()) order.token = mFolders->tree()->token(medium);
	order.drive = DriveBox::remembered(order.token);
	if(!lookAt(order)) return;
	enqueue(order);
}

// The file by which it was recognized is not there any more, or it is that of another disk
ScanJob::LostMark MainWin::askLostMark(const QString &name, bool other)
{
	if(other) {
		QMessageBox box(QMessageBox::Warning, tr("Refresh medium"), tr("This disk has another ID file than the medium \"%1\". Shall it take its place in the catalog?").arg(plain(name)), QMessageBox::Cancel, this);
		box.setInformativeText(tr("The catalog no longer recognizes the disk from before as this medium then. To keep both, cancel and read this one as a medium of its own."));
		QPushButton *replace = box.addButton(tr("Use this disk"), QMessageBox::AcceptRole);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		return (box.clickedButton() == replace) ? ScanJob::OtherMedium : ScanJob::StopRefresh;
	}

	QMessageBox box(QMessageBox::Question, tr("Refresh medium"), tr("The ID file of the medium \"%1\" is missing. Is this still the same disk?").arg(plain(name)), QMessageBox::Cancel, this);
	box.setInformativeText(tr("The same disk gets a file with its old number again. A copy or a replacement gets a new number, and the catalog no longer recognizes the disk from before as this medium. To keep both, cancel and read the copy as a medium of its own."));
	QPushButton *same  = box.addButton(tr("The same disk"), QMessageBox::AcceptRole);
	QPushButton *copy  = box.addButton(tr("Copy or replacement"), QMessageBox::AcceptRole);
	box.setDefaultButton(QMessageBox::Cancel);
	box.exec();
	return (box.clickedButton() == same) ? ScanJob::SameMedium : (box.clickedButton() == copy) ? ScanJob::OtherMedium : ScanJob::StopRefresh;
}

void MainWin::editMedium()
{
	const Hold hold(this);

	const DataBase::Id medium = currentMedium();
	if((medium == FolderRecord::TopLevel) || !checkCatalog()) return;

	const ScanOrder *reading = mQueue->ofMedium(medium);
	MediumWin		 dialog(mDB, medium, this, mQueue->newNames(), (reading != nullptr) && (reading->state == ScanOrder::Running));
	if(!dialog.exec()) return;
	mQueue->renameMedium(medium, dialog.name());
	if(const ScanOrder *order = mQueue->ofMedium(medium)) mQueue->change(order->number, [kind = dialog.drive()](ScanOrder &changed) { changed.drive = kind; });
	for(const Active &one : std::as_const(mActive)) {
		const ScanOrder *order = mQueue->find(one.order);
		if((order == nullptr) || (order->medium != medium)) continue;
		mJobBar->rename(one.job, order->title());
		if(ScanJob *job = qobject_cast<ScanJob *>(one.job)) job->rename(dialog.name());
	}
	nameChanged(medium, medium, dialog.name());
}

// Everything that shows names of folders
void MainWin::nameChanged(DataBase::Id medium, DataBase::Id folder, const QString &name, const std::shared_ptr<DuplicateChoice> &choice)
{
	mFoldersLoading = false;		// one that is on its way may be too old
	// one that still has to be saved is not lost, it knows folders by their numbers
	mRenamed = Renamed{folder, name, ((choice == nullptr) && mRenamed.has_value()) ? mRenamed->choice : choice};
	loadFolders();
	loadUnfinished();
	if((mUnreadableWin == nullptr) || !mUnreadableWin->isVisible() || !mUnreadableWin->shows(medium) || (mReaders == nullptr)) return;

	const QString token = mUnreadableWin->token(medium);
	mReaders->slow.add([this, medium, token](const CatalogReader::Reading &reading) {
		QSqlQuery query = reading.db.newQuery();
		query.prepare("SELECT name FROM Folder WHERE id = ?");
		query.addBindValue(medium);
		if(!query.exec() || !query.next()) return false;
		const QString name = query.value(0).toString();
		reading.deliver([this, medium, token, name] { showUnreadable(medium, name, token, false); });
		return true;
	});
}

// Somebody has renamed it on the medium, or is about to. Only the catalog is changed.
void MainWin::renameFolder()
{
	const Hold hold(this);

	const QModelIndex index = mTree->currentIndex();
	if(!mActive.isEmpty() || (mRenaming != nullptr) || !index.parent().parent().isValid() || !checkCatalog()) return;
	const DataBase::Id		medium = currentMedium(), folder = index.data(FolderModel::IdRole).toLongLong(), parent = index.parent().data(FolderModel::IdRole).toLongLong();
	const FolderTreePointer tree   = mFolders->tree();
	const QString			before = tree->nodes().at(tree->find(folder)).name;

	QInputDialog dialog(this);
	dialog.setWindowTitle(tr("Rename folder in the catalog"));
	dialog.setLabelText(tr("This changes only the catalog. Please give the folder the same name on the medium, before the medium is refreshed: otherwise it counts as missing there, and \"Remove missing\" deletes its previews and the details you entered.\n\nName of the folder on the medium:"));
	for(QLabel *label : dialog.findChildren<QLabel *>()) label->setWordWrap(true);
	dialog.setTextValue(before);
	dialog.resize(520, dialog.sizeHint().height());

	QString name;
	for(;;) {
		if(dialog.exec() != QDialog::Accepted) return;
		name = dialog.textValue();
		if(name == before) return;
		const QString problem = FolderRecord::nameProblem(name);
		if(problem.isEmpty()) break;
		QMessageBox::warning(this, dialog.windowTitle(), problem);
	}
	if(!mActive.isEmpty() || (mReaders == nullptr)) return;

	const auto			  outcome = std::make_shared<FolderRecord::Renamed>(FolderRecord::FolderGone);
	const QString		  file	  = mDB->file(), title = dialog.windowTitle();
	const DuplicateChoice choice  = DuplicateChoice::load(file, *tree);		// remembers folders by their names
	mRenaming = std::make_unique<Hold>(this);
	updateActions();
	write([=](DataBase &db) { return FolderRecord::rename(&db, medium, folder, parent, before, name, *outcome); }, [=](bool ok) {
		mRenaming.reset();
		updateActions();
		if(!ok) {
			QMessageBox::critical(this, title, tr("The catalog cannot be written."));
			return;
		}
		if(*outcome == FolderRecord::NameTaken) {
			QMessageBox::warning(this, title, tr("There is already a folder \"%1\" here in the catalog, perhaps because the medium was refreshed after the folder had been renamed.").arg(plain(name)) + "\n\n"
											  + tr("To keep the previews and details of \"%1\": first give the other folder a name in the catalog that is not on the medium, then rename this one. The next refresh finds the other one missing, \"Remove missing\" removes it, together with all other files that are missing on the medium.").arg(plain(before)));
			return;
		}
		if(*outcome == FolderRecord::FolderGone) {
			QMessageBox::warning(this, title, tr("The folder is not in the catalog any more as it was shown. Please try again."));
			loadFolders();
			return;
		}
		// what is not read yet is looked for under the new name, so that has to be compared first
		if(const ScanOrder *order = mQueue->ofMedium(medium)) mQueue->change(order->number, [](ScanOrder &changed) { changed.contentOnly = false; });
		nameChanged(medium, folder, name, std::make_shared<DuplicateChoice>(choice));
	});
}

void MainWin::removeMedium()
{
	const Hold hold(this);

	QString			   name;
	const DataBase::Id medium = currentMedium(&name);
	if(medium == FolderRecord::TopLevel) return;

	QMessageBox box(QMessageBox::Warning, tr("Remove medium"), tr("Remove \"%1\" with all its previews and the details you entered from the catalog?").arg(plain(name)), QMessageBox::Cancel, this);
	box.setInformativeText(tr("The files on the medium itself are not touched."));
	QPushButton *remove = box.addButton(tr("Remove"), QMessageBox::DestructiveRole);
	box.setDefaultButton(QMessageBox::Cancel);
	const QString token = mFolders->tree()->token(medium);		// of the one that is shown
	box.exec();

	if(box.clickedButton() != remove) return;

	RemoveJob *job = new RemoveJob(mDB->file(), medium, token, name);
	connect(job, &RemoveJob::removed, this, [this, medium, token] {
		DriveBox::remember(token, Drive::Automatic);
		ScanReport::forget(token);
		mQueue->removeMedium(medium);
		loadFolders();
	});
	startJob(job);
}

void MainWin::importCdCat()
{
	const Hold hold(this);

	const QString fileName = QFileDialog::getOpenFileName(this, tr("Import CdCat catalog"), QString(), tr("CdCat export (*.xml)"));

	if(fileName.isEmpty() || !checkCatalog()) return;
	if(mDB->getSettings()->selection().isEmpty()) editSettings();
	if(!mDB->getSettings()->selection().isEmpty()) startJob(new CdCatImporter(mDB->file(), fileName));
}

void MainWin::compactCatalog()
{
	const Hold hold(this);

	if(!checkCatalog()) return;

	CompactJob *job = new CompactJob(mDB->file());
	startJob(job, [this, job] {
		const QLocale locale;
		const auto	  size	= [&locale](qint64 bytes) { return locale.formattedDataSize(bytes, 2); };
		const qint64  freed = job->before() - job->after();
		QString		  text;
		QStringList	  more;

		if(job->result() == Job::Cancelled) text = tr("Cancelled. %1 were freed until then.").arg(size(freed));
		else if(freed > 0)					text = tr("The catalog is %1 smaller now.").arg(size(freed));
		else								text = tr("The catalog is as small as it can be, there was no unused space in it.");

		if(freed > 0) {
			more << tr("Before: %1").arg(size(job->before())) << tr("Now: %1").arg(size(job->after()));
			if(job->seconds() > 0) more << tr("Duration: %1").arg(QTime(0, 0).addSecs(static_cast<int>(qMin<qint64>(job->seconds(), 86399))).toString("h:mm:ss"));
		} else {
			more << tr("Size: %1").arg(size(job->after()));
		}
		if(job->unused() > 0) more << tr("Still unused in it: %1").arg(size(job->unused()));
		more << QString() << tr("Only unused space is freed, previews and details stay as they are. When a medium is removed or previews are made smaller, that happens by itself. The statistics show how much the previews need.");

		QMessageBox	 box(QMessageBox::Information, job->title(), text, QMessageBox::Close, this);
		box.setObjectName("compacted");
		box.setInformativeText(more.join('\n'));
		QPushButton *show = box.addButton(tr("Show statistics"), QMessageBox::ActionRole);
		box.setDefaultButton(QMessageBox::Close);
		box.exec();
		if(box.clickedButton() == show) mStatistics->trigger();
	});
}

void MainWin::editSettings()
{
	const Hold hold(this);

	if(!checkCatalog()) return;

	SettingsWin dialog(mDB, this);
	if(!dialog.exec()) return;
	loadUnfinished();

	// the quick one first
	const CatalogSettings before = dialog.before(), after = *mDB->getSettings();
	const auto			  what	 = dialog.shrink();
	const QString		  later	 = tr("The settings of the catalog have a button to make the larger ones smaller.");
	const auto			  shrink = [this, before, after, what, later] {
		if((what == SettingsWin::Nothing) || (mDB == nullptr)) return;
		ShrinkJob *job = new ShrinkJob(mDB->file(), (what == SettingsWin::All) ? std::optional<CatalogSettings>() : before, after);
		startJob(job, [this, job, later] {
			const QString text = tr("%n file(s) with smaller previews", nullptr, static_cast<int>(job->files()));
			entryChanged();		// some of what is shown may be gone
			if(job->result() == Job::Succeeded) statusBar()->showMessage(text, 10000);
			else QMessageBox::information(this, job->title(), text + "\n\n" + tr("The others are as they were.") + ' ' + later);
		});
	};
	if(!dialog.isOutdated()) {
		shrink();
		return;
	}
	OutdateJob *job = new OutdateJob(mDB->file(), before, after);
	startJob(job, [this, job, shrink, what, later] {
		if(job->result() == Job::Succeeded) shrink();
		else QMessageBox::information(this, job->title(), tr("Not all files are marked to be read again with larger previews.") + ((what == SettingsWin::Nothing) ? QString() : ' ' + later));
	});
}

void MainWin::exportPages()
{
	const Hold hold(this);

	if(!checkCatalog() || !finishWrites()) return;

	QList<ExportWin::Scope> scopes;
	QString					name;
	const QString			catalog = QFileInfo(mDB->file()).completeBaseName();
	const DataBase::Id		medium = currentMedium(&name), folder = currentFolder();
	scopes << ExportWin::Scope{tr("The whole catalog"), catalog, FolderRecord::TopLevel, {}};
	if(medium != FolderRecord::TopLevel) scopes << ExportWin::Scope{tr("Medium \"%1\"").arg(name), name, medium, {}};
	if((folder != medium) && (folder != FolderRecord::TopLevel)) scopes << ExportWin::Scope{tr("Folder \"%1\"").arg(mTree->currentIndex().data().toString()), mTree->currentIndex().data().toString(), folder, {}};

	QSet<DataBase::Id> shown, selected;
	for(int i = 0; i < mEntries->rowCount(); i++) if(!mEntries->item(i).isFolder) shown << mEntries->item(i).id;
	const QList<EntryModel::Item> items = selectedFiles();
	for(const EntryModel::Item &item : items) selected << item.id;
	if(mEntries->isSearch() && !shown.isEmpty()) scopes << ExportWin::Scope{tr("The %n file(s) that are listed now", nullptr, static_cast<int>(shown.size())), catalog, FolderRecord::TopLevel, shown};
	if(selected.size() > 1) scopes << ExportWin::Scope{tr("The %n selected file(s)", nullptr, static_cast<int>(selected.size())), catalog, FolderRecord::TopLevel, selected};

	ExportWin dialog(scopes, mDB->isProtected(), this);
	if(!dialog.exec()) return;
	HtmlExport *job = new HtmlExport(mDB->file(), dialog.options());
	startJob(job, [this, job] {
		if(job->result() != Job::Succeeded) return;
		const QString start = job->startPage();
		QMessageBox	  box(QMessageBox::Information, job->title(), tr("%n file(s) exported.", nullptr, job->files()), QMessageBox::Close, this);
		box.setInformativeText(plain(QDir::toNativeSeparators(start)));
		QPushButton *show = box.addButton(tr("Open in the browser"), QMessageBox::AcceptRole);
		box.exec();
		if(box.clickedButton() == show) QDesktopServices::openUrl(QUrl::fromLocalFile(start));
	});
}

void MainWin::changePassword()
{
	const Hold hold(this);

	PasswordWin dialog(PasswordWin::Change, this);
	if(!checkCatalog() || !dialog.exec()) return;

	if(mDB->isWhollyEncrypted()) {
		startEncrypting(mDB->file(), dialog.oldPassword(), dialog.password());
		return;
	}

	QApplication::setOverrideCursor(Qt::WaitCursor);
	const Cipher::Result result = mDB->changePassword(dialog.oldPassword(), dialog.password());
	QApplication::restoreOverrideCursor();
	if(result == Cipher::Ready)				 statusBar()->showMessage(tr("The password has been changed."), 10000);
	else if(result == Cipher::PasswordWrong) QMessageBox::warning(this, dialog.windowTitle(), tr("The old password is wrong."));
	else									 QMessageBox::critical(this, dialog.windowTitle(), tr("The catalog cannot be written."));
}

void MainWin::encryptCatalog()
{
	const Hold hold(this);

	if(!checkCatalog()) return;
	PasswordWin dialog(mDB->isProtected() ? PasswordWin::EncryptAll : PasswordWin::Encrypt, this);
	if(!dialog.exec()) return;

	const QFileInfo now(mDB->file());
	QFileDialog		place(this, tr("Where to put the encrypted catalog"), now.absolutePath(), tr("Thumbarium catalog (*.thumbarium)"));
	place.setAcceptMode(QFileDialog::AcceptSave);
	place.setDefaultSuffix("thumbarium");
	place.setOption(QFileDialog::DontConfirmOverwrite);
	place.selectFile(tr("%1 encrypted").arg(now.completeBaseName()) + ".thumbarium");
	if(!place.exec() || place.selectedFiles().isEmpty()) return;
	const QString target = place.selectedFiles().constFirst();
	if(QFileInfo::exists(target)) {		// the one from before must not go before the new one was seen
		QMessageBox::warning(this, dialog.windowTitle(), tr("%1 exists already. Please choose another name.").arg(plain(QDir::toNativeSeparators(target))));
		return;
	}
	startEncrypting(target, dialog.oldPassword(), dialog.password());
}

// The new file takes the place of the catalog, or is another one next to it. What the
// program knows about the catalog goes with it. Meanwhile the catalog is closed and the
// window does nothing: whatever was changed now would be missing in the new file. By value:
// the name of the open catalog goes with it.
void MainWin::startEncrypting(QString target, QString password, QString newPassword)
{
	const QString source = mDB->file();
	const bool	  same	 = (target == source);
	const QString title	 = same ? tr("Change password") : tr("Encrypt catalog");

	if(!mActive.isEmpty() || !finishWrites()) return;
	if(mDB->isProtected()) {
		const auto right = std::make_shared<bool>(false);
		const auto error = std::make_shared<QString>();
		if(!Background::run(this, tr("Opening the catalog ..."), [right, error, source, password] {
			DataBase probe;
			probe.setFile(source);
			*right = !password.isEmpty() && probe.init() && probe.open(password);
			*error = probe.needsPassword() ? QString() : probe.errorText();
		})) return;
		if(!*right) {
			QMessageBox::warning(this, title, error->isEmpty() ? tr("The old password is wrong.") : *error);
			return;
		}
	}

	const QList<ScanOrder>		orders = mQueue->orders();
	const FolderTreePointer		tree   = mFolders->tree();		// all numbers stay the same
	const DuplicateChoice		choice = DuplicateChoice::load(source, *tree);
	QHash<QString, QStringList> reports;
	for(int node : tree->nodes().constFirst().children) {
		const QString	  token	  = tree->token(tree->nodes().at(node).id);
		const QStringList folders = ScanReport::folders(token);
		if(!folders.isEmpty()) reports.insert(token, folders);
	}

	EncryptJob job(source, target, password, newPassword);
	replaceCatalog(nullptr);
	updateActions();
	{
		QProgressDialog wait(job.title(), QProgressDialog::tr("Cancel"), 0, 1000, this);
		QEventLoop		loop;
		const auto		enabled = qScopeGuard([this] { setEnabled(true); });
		wait.setWindowTitle(title);
		wait.setWindowModality(Qt::WindowModal);
		wait.setMinimumDuration(0);
		wait.setAutoReset(false);
		wait.setAutoClose(false);
		connect(&job, &Job::progress, &wait, [&wait](const JobProgress &state) { if(!wait.wasCanceled() && (state.fraction >= 0.0)) wait.setValue(static_cast<int>(1000 * state.fraction)); });
		connect(&wait, &QProgressDialog::canceled, &job, &Job::cancel, Qt::DirectConnection);
		connect(&job, &QThread::finished, &loop, &QEventLoop::quit);
		setEnabled(false);		// also after "Cancel", until it has stopped
		job.start();
		wait.show();
		loop.exec();
	}

	const bool done = (job.result() == Job::Succeeded);
	if(job.result() == Job::Failed) QMessageBox::critical(this, title, plain(job.errorText()));
	if(!useCatalog(done ? target : source, false, done ? newPassword : password) || !done) return;

	// from now on nobody can read it in the settings
	for(ScanOrder order : orders) if(mQueue->ofMedium(order.medium) == nullptr) mQueue->add(order);
	choice.save(target, *tree);
	for(auto it = reports.cbegin(); it != reports.cend(); ++it) ScanReport::setFolders(it.key(), it.value());
	updateOffer();
	if(same) {
		statusBar()->showMessage(tr("The password has been changed."), 10000);
		return;
	}
	ScanQueue::forget(source);
	DuplicateChoice::forget(source);
	AppSettings settings;
	if(QFileInfo(settings.value("startCatalog").toString()) == QFileInfo(source)) settings.setValue("startCatalog", QFileInfo(target).absoluteFilePath());
	updateStart();

	QMessageBox box(QMessageBox::Information, tr("Encrypt catalog"), tr("The encrypted catalog is complete and open now."), QMessageBox::Ok, this);
	box.setInformativeText(tr("The one from before is still there, and everybody can read what is not encrypted in it: %1\n\nPlease look whether everything is in the new one, then delete the old file yourself.").arg(plain(QDir::toNativeSeparators(source))));
	box.exec();
}

void MainWin::about()
{
	QMessageBox		box(this);
	const QDateTime built = QDateTime::fromString(qApp->property("buildTime").toString(), Qt::ISODate).toLocalTime();

	box.setWindowTitle(tr("About Thumbarium"));
	box.setIconPixmap(Icons::pixmap("thumbarium", 64, palette().color(QPalette::WindowText), devicePixelRatioF()));
	box.setTextFormat(Qt::RichText);
	box.setText(QString("<h3>Thumbarium %1</h3>").arg(THUMBARIUM_VERSION)
				+ (built.isValid() ? "<p>" + tr("Compiled on %1").arg(QLocale().toString(built, QLocale::ShortFormat)) + "</p>" : QString())
				+ tr("<p>Offline media catalogue.</p>"
					 "<p>Copyright (C) 2015-2026 Ronny Krueger</p>"
					 "<p>Free software under the GNU General Public License, version 3 or later, without any warranty.</p>"
					 "<p>Uses Qt %1, FFmpeg (LGPL), dav1d (BSD), LibRaw (LGPL), Exiv2 (GPL), MuPDF (AGPL), libarchive (BSD), Monocypher (BSD), SQLite with SQLite3 Multiple Ciphers (MIT) and icons by Lucide (ISC).</p>").arg(qVersion()));
	box.setDefaultButton(box.addButton(QMessageBox::Close));
	QPushButton *qt = box.addButton(tr("About Qt"), QMessageBox::HelpRole);
	box.exec();
	if(box.clickedButton() == qt) QApplication::aboutQt();
}
