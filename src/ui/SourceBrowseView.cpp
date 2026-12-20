#include "SourceBrowseView.h"
#include "ThemeManager.h"
#include "WebViewDialog.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QScrollArea>
#include <QDialog>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QFrame>
#include <QIcon>
#include <QPushButton>

// --- Advanced source filters (Mihon parity) --------------------------------
// Contract with the JS extension (mirrors Mihon's filter model, string
// types so the descriptor reads naturally in JS):
//   { type: "header"|"separator", name? }               non-input
//   { type: "text",     name, default? }                value: string
//   { type: "select",   name, values: [..], default? }  value: int index
//   { type: "checkbox", name, default? }                value: bool
//   { type: "tristate", name, default? }                value: 0 ignore / 1 include / 2 exclude
//   { type: "sort",     name, values: [..], defaultAscending? } value: {index, ascending}
//   { type: "group",    name, filters: [..] }           flattened in order
// The state passed to getSearchManga(query, page, filters) is the same
// array, entry-for-entry, each input entry carrying its "value".
namespace {

QVariantMap asFilterMap(const QVariant& v)
{
    return v.canConvert<QVariantMap>() ? v.toMap() : QVariantMap();
}

QVariant initialFilterValue(const QVariantMap& desc)
{
    const QString type = desc.value("type").toString();
    if (type == QLatin1String("text"))
        return desc.value("default").toString();
    if (type == QLatin1String("select")) {
        const int def = desc.value("default", 0).toInt();
        return def;
    }
    if (type == QLatin1String("checkbox"))
        return desc.value("default", false).toBool();
    if (type == QLatin1String("tristate"))
        return desc.value("default", 0).toInt();
    if (type == QLatin1String("sort"))
        return QVariantMap{{"index", 0},
                           {"ascending", desc.value("defaultAscending", false).toBool()}};
    return QVariant(); // header / separator / unknown
}

// Flatten the descriptor list: groups contribute their child filters in
// order. Returns one flat list of input descriptors (headers/separators
// kept for UI layout).
QVariantList flattenFilterDescriptors(const QVariantList& descriptors)
{
    QVariantList out;
    for (const QVariant& v : descriptors) {
        const QVariantMap desc = asFilterMap(v);
        if (desc.value("type").toString() == QLatin1String("group")) {
            out.append(QVariantMap{{"type", "header"}, {"name", desc.value("name").toString()}});
            out.append(flattenFilterDescriptors(desc.value("filters").toList()));
        } else {
            out.append(desc);
        }
    }
    return out;
}

} // namespace

SourceBrowseView::SourceBrowseView(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](ThemeManager::Theme) {
        restyle();
    });
}

void SourceBrowseView::setupUi()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Header Toolbar (Mihon source toolbar: back arrow | source name)
    QWidget *header = new QWidget(this);
    header->setFixedHeight(56);
    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(8, 0, 16, 0);

    QPushButton *backBtn = new QPushButton(tr("←"), this);
    backBtn->setFlat(true);
    backBtn->setProperty("flatIcon", true);
    backBtn->setFixedSize(40, 40);
    backBtn->setCursor(Qt::PointingHandCursor);
    connect(backBtn, &QPushButton::clicked, this, &SourceBrowseView::backRequested);
    headerLayout->addWidget(backBtn);

    m_sourceNameLabel = new QLabel(tr("Source"), this);
    headerLayout->addWidget(m_sourceNameLabel, 1);

    mainLayout->addWidget(header);

    // Search and Filter Bar
    QWidget *searchBar = new QWidget(this);
    QVBoxLayout *searchLayout = new QVBoxLayout(searchBar);
    searchLayout->setContentsMargins(16, 4, 16, 10);
    searchLayout->setSpacing(10);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(tr("Search source..."));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setFixedHeight(40);
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &SourceBrowseView::onSearchTriggered);
    searchLayout->addWidget(m_searchEdit);

    QHBoxLayout *filterLayout = new QHBoxLayout();
    m_popularBtn = new QPushButton(tr("Popular"), this);
    m_latestBtn = new QPushButton(tr("Latest"), this);
    m_popularBtn->setCheckable(true);
    m_latestBtn->setCheckable(true);
    m_popularBtn->setCursor(Qt::PointingHandCursor);
    m_latestBtn->setCursor(Qt::PointingHandCursor);

    connect(m_popularBtn, &QPushButton::clicked, this, &SourceBrowseView::onPopularClicked);
    connect(m_latestBtn, &QPushButton::clicked, this, &SourceBrowseView::onLatestClicked);

    m_siteWebViewBtn = new QPushButton(tr("Open in WebView"), this);
    m_siteWebViewBtn->setCursor(Qt::PointingHandCursor);
    m_siteWebViewBtn->setToolTip(
        tr("Open the source's site in a WebView — solve bot challenges manually; "
           "the cookies carry over to browsing"));
    connect(m_siteWebViewBtn, &QPushButton::clicked, this, &SourceBrowseView::onOpenSiteWebView);

    m_filterBtn = new QPushButton(this);
    m_filterBtn->setIcon(QIcon(":/icons/filter.svg"));
    m_filterBtn->setToolTip(tr("Advanced filters"));
    m_filterBtn->setCursor(Qt::PointingHandCursor);
    m_filterBtn->hide(); // shown when the source provides a filter list
    connect(m_filterBtn, &QPushButton::clicked, this, &SourceBrowseView::onFiltersClicked);

    filterLayout->addWidget(m_popularBtn);
    filterLayout->addWidget(m_latestBtn);
    filterLayout->addWidget(m_filterBtn);
    filterLayout->addStretch();
    filterLayout->addWidget(m_siteWebViewBtn);
    searchLayout->addLayout(filterLayout);

    mainLayout->addWidget(searchBar);

    // Progress Bar and Status Label
    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 0); // indeterminate
    m_progressBar->setFixedHeight(4);
    m_progressBar->setTextVisible(false);
    m_progressBar->hide();
    mainLayout->addWidget(m_progressBar);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->hide();
    mainLayout->addWidget(m_statusLabel);

    // Content: Manga List
    m_mangaListView = new MangaListView(this);
    connect(m_mangaListView, &MangaListView::mangaSelected, this, &SourceBrowseView::mangaSelected);
    connect(m_mangaListView, &MangaListView::backRequested, this, &SourceBrowseView::backRequested);
    mainLayout->addWidget(m_mangaListView);

    connect(&m_watcher, &QFutureWatcher<QList<Manga>>::finished, this, &SourceBrowseView::onMangaFetchFinished);
    connect(m_mangaListView, &MangaListView::bottomReached, this, &SourceBrowseView::requestNextPage);

    restyle();
}

void SourceBrowseView::restyle()
{
    const M3Colors& c = ThemeManager::instance().colors();
    m_sourceNameLabel->setStyleSheet(QStringLiteral(
        "background: transparent; font-weight: 600; font-size: 17px; color: %1;")
        .arg(c.onBackground.name()));
    m_statusLabel->setStyleSheet(QStringLiteral(
        "background: transparent; color: %1; padding: 10px; font-size: 14px;")
        .arg(c.onSurfaceVariant.name()));

    // Popular/Latest act as filter chips: checked = secondaryContainer pill
    QString chipQss = QStringLiteral(
        "QPushButton { background: transparent; border: 1px solid %1; border-radius: 20px;"
        "  color: %2; padding: 7px 18px; font-weight: 500; }"
        "QPushButton:hover { background: %3; }"
        "QPushButton:checked { background-color: %4; border-color: %4; color: %5; }")
        .arg(c.outlineVariant.name(), c.onSurface.name(),
             ThemeManager::rgba(c.onSurface, 0.08f),
             c.secondaryContainer.name(), c.onSecondaryContainer.name());
    m_popularBtn->setStyleSheet(chipQss);
    m_latestBtn->setStyleSheet(chipQss);
    if (m_filterBtn) m_filterBtn->setStyleSheet(chipQss);
}

void SourceBrowseView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        emit backRequested();
    } else {
        QWidget::mousePressEvent(event);
    }
}

void SourceBrowseView::setSource(SourceBase *source)
{
    m_source = source;
    if (m_source) {
        m_sourceNameLabel->setText(m_source->name());
        m_latestBtn->setVisible(m_source->supportsLatest());
        loadFilterDescriptors();
        onPopularClicked(); // Default to popular
    }
}

void SourceBrowseView::refresh()
{
    if (m_source) {
        onPopularClicked();
    }
}

void SourceBrowseView::onSearchTriggered()
{
    if (!m_source || m_watcher.isRunning()) return;

    m_popularBtn->setChecked(false);
    m_latestBtn->setChecked(false);

    m_currentQuery = m_searchEdit->text();
    startFetch(Mode::Search, 1);
}

void SourceBrowseView::onPopularClicked()
{
    if (!m_source || m_watcher.isRunning()) return;

    m_popularBtn->setChecked(true);
    m_latestBtn->setChecked(false);

    startFetch(Mode::Popular, 1);
}

void SourceBrowseView::onLatestClicked()
{
    if (!m_source || m_watcher.isRunning()) return;

    m_popularBtn->setChecked(false);
    m_latestBtn->setChecked(true);

    startFetch(Mode::Latest, 1);
}

// --- Advanced source filters ------------------------------------------------

void SourceBrowseView::loadFilterDescriptors()
{
    m_filterDescriptors.clear();
    m_filterState.clear();
    if (!m_source) {
        rebuildFilterButton();
        return;
    }
    m_filterDescriptors = flattenFilterDescriptors(m_source->getFilterList());
    // Seed the state with every entry at its default value; entries carry
    // their descriptor fields plus "value", so the extension reads the same
    // array it returned from getFilterList() with values filled in.
    for (const QVariant& v : m_filterDescriptors) {
        QVariantMap stateEntry = asFilterMap(v);
        stateEntry.insert("value", initialFilterValue(stateEntry));
        m_filterState.append(stateEntry);
    }
    rebuildFilterButton();
}

void SourceBrowseView::rebuildFilterButton()
{
    if (!m_filterBtn) return;
    m_filterBtn->setVisible(!m_filterDescriptors.isEmpty());
    m_filterBtn->setText(filtersChanged() ? tr("Filters •") : tr("Filters"));
}

bool SourceBrowseView::filtersChanged() const
{
    if (m_filterState.size() != m_filterDescriptors.size()) return true;
    for (int i = 0; i < m_filterState.size(); ++i) {
        const QVariantMap stateEntry = m_filterState[i].toMap();
        const QVariant current = stateEntry.value("value");
        const QVariant initial = initialFilterValue(stateEntry);
        if (current.typeId() != initial.typeId()) return true;
        if (current != initial) return true;
    }
    return false;
}

// Filter sheet: a modal dialog built dynamically from the descriptor list.
// Apply writes the editors' values back into m_filterState and re-runs the
// search when one is active; Reset restores the descriptor defaults.
void SourceBrowseView::onFiltersClicked()
{
    if (!m_source || m_filterDescriptors.isEmpty()) return;

    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Filters — %1").arg(m_source->name()));
    dialog.setModal(true);
    dialog.setMinimumWidth(380);

    QVBoxLayout *outerLayout = new QVBoxLayout(&dialog);
    QScrollArea *scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QWidget *form = new QWidget(&dialog);
    QVBoxLayout *formLayout = new QVBoxLayout(form);
    formLayout->setContentsMargins(12, 12, 12, 12);
    formLayout->setSpacing(10);

    struct Editor {
        QString type;
        QVariantMap desc;
        QWidget *widget = nullptr;
    };
    QList<Editor> editors;

    const M3Colors& c = ThemeManager::instance().colors();
    auto headerStyle = QStringLiteral("font-weight: 600; color: %1; background: transparent;")
                           .arg(c.onSurfaceVariant.name());

    for (int i = 0; i < m_filterDescriptors.size(); ++i) {
        const QVariantMap desc = m_filterDescriptors[i].toMap();
        const QString type = desc.value("type").toString();
        const QString name = desc.value("name").toString();
        const QVariant current = m_filterState.size() == m_filterDescriptors.size()
            ? m_filterState[i].toMap().value("value")
            : initialFilterValue(desc);

        if (type == QLatin1String("header")) {
            QLabel *label = new QLabel(name, form);
            label->setStyleSheet(headerStyle);
            formLayout->addWidget(label);
            continue;
        }
        if (type == QLatin1String("separator")) {
            QFrame *line = new QFrame(form);
            line->setFrameShape(QFrame::HLine);
            line->setFrameShadow(QFrame::Sunken);
            formLayout->addWidget(line);
            continue;
        }

        Editor editor{type, desc, nullptr};
        if (type == QLatin1String("text")) {
            QLineEdit *edit = new QLineEdit(current.toString(), form);
            edit->setPlaceholderText(name);
            formLayout->addWidget(edit);
            editor.widget = edit;
        } else if (type == QLatin1String("select")) {
            formLayout->addWidget(new QLabel(name, form));
            QComboBox *combo = new QComboBox(form);
            const QStringList values = desc.value("values").toStringList();
            combo->addItems(values);
            const int idx = current.toInt();
            combo->setCurrentIndex(idx >= 0 && idx < combo->count() ? idx : 0);
            formLayout->addWidget(combo);
            editor.widget = combo;
        } else if (type == QLatin1String("checkbox")) {
            QCheckBox *check = new QCheckBox(name, form);
            check->setChecked(current.toBool());
            formLayout->addWidget(check);
            editor.widget = check;
        } else if (type == QLatin1String("tristate")) {
            // Mihon TriState: unchecked = ignore, partial = include, checked = exclude
            QCheckBox *check = new QCheckBox(name, form);
            check->setTristate(true);
            const int stateValue = current.toInt();
            check->setCheckState(stateValue == 1 ? Qt::PartiallyChecked
                                : stateValue == 2 ? Qt::Checked
                                                  : Qt::Unchecked);
            formLayout->addWidget(check);
            editor.widget = check;
        } else if (type == QLatin1String("sort")) {
            formLayout->addWidget(new QLabel(name, form));
            QHBoxLayout *row = new QHBoxLayout();
            QComboBox *combo = new QComboBox(form);
            combo->addItems(desc.value("values").toStringList());
            QVariantMap sortValue = current.toMap();
            combo->setCurrentIndex(sortValue.value("index", 0).toInt());
            QPushButton *orderBtn = new QPushButton(
                sortValue.value("ascending", false).toBool() ? tr("Ascending") : tr("Descending"),
                form);
            orderBtn->setCheckable(true);
            orderBtn->setChecked(sortValue.value("ascending", false).toBool());
            connect(orderBtn, &QPushButton::toggled, orderBtn, [orderBtn](bool up) {
                orderBtn->setText(up ? tr("Ascending") : tr("Descending"));
            });
            row->addWidget(combo, 1);
            row->addWidget(orderBtn);
            formLayout->addLayout(row);
            // Composite editor: combo + button; packed via a container.
            QWidget *container = new QWidget(form);
            container->setLayout(new QVBoxLayout());
            container->layout()->setContentsMargins(0, 0, 0, 0);
            // store the pair on the container for value extraction
            container->setProperty("sortCombo", QVariant::fromValue(combo));
            container->setProperty("sortOrder", QVariant::fromValue(orderBtn));
            editor.widget = container;
        }

        if (editor.widget) editors.append(editor);
    }
    formLayout->addStretch();
    scroll->setWidget(form);
    outerLayout->addWidget(scroll);

    QHBoxLayout *buttons = new QHBoxLayout();
    QPushButton *resetBtn = new QPushButton(tr("Reset"), &dialog);
    QPushButton *applyBtn = new QPushButton(tr("Apply"), &dialog);
    applyBtn->setDefault(true);
    buttons->addWidget(resetBtn);
    buttons->addStretch();
    buttons->addWidget(applyBtn);
    outerLayout->addLayout(buttons);

    connect(resetBtn, &QPushButton::clicked, &dialog, [&dialog]() {
        dialog.done(QDialog::Accepted + 1); // Reset: restore defaults, re-search
    });
    connect(applyBtn, &QPushButton::clicked, &dialog, [this, &dialog, editors]() {
        // Editors were created in the same order as the input descriptors,
        // so write their values back row-for-row.
        int editorRow = 0;
        for (int i = 0; i < m_filterState.size(); ++i) {
            QVariantMap stateEntry = m_filterState[i].toMap();
            const QString type = stateEntry.value("type").toString();
            if (type == QLatin1String("header") || type == QLatin1String("separator")) continue;
            const Editor& editor = editors[editorRow++];
            QVariant value;
            if (editor.type == QLatin1String("text")) {
                value = static_cast<QLineEdit *>(editor.widget)->text();
            } else if (editor.type == QLatin1String("select")) {
                value = static_cast<QComboBox *>(editor.widget)->currentIndex();
            } else if (editor.type == QLatin1String("checkbox")) {
                value = static_cast<QCheckBox *>(editor.widget)->isChecked();
            } else if (editor.type == QLatin1String("tristate")) {
                const Qt::CheckState cs = static_cast<QCheckBox *>(editor.widget)->checkState();
                value = cs == Qt::PartiallyChecked ? 1 : cs == Qt::Checked ? 2 : 0;
            } else if (editor.type == QLatin1String("sort")) {
                QComboBox *combo = editor.widget->property("sortCombo").value<QComboBox *>();
                QPushButton *orderBtn = editor.widget->property("sortOrder").value<QPushButton *>();
                value = QVariantMap{{"index", combo ? combo->currentIndex() : 0},
                                    {"ascending", orderBtn ? orderBtn->isChecked() : false}};
            }
            stateEntry.insert("value", value);
            m_filterState[i] = stateEntry;
        }
        rebuildFilterButton();
        dialog.done(QDialog::Accepted); // Apply: re-search
    });

    const int result = dialog.exec();
    // Either Apply or Reset re-runs the listing (Mihon behaviour): with a
    // query it re-searches; without one it searches the empty query so the
    // filters shape the browse list itself. Plain close leaves the stored
    // state untouched.
    const bool stateTouched = (result == QDialog::Accepted || result == QDialog::Accepted + 1);
    if (stateTouched && !m_watcher.isRunning()) {
        onSearchTriggered();
    }
}

// Fetch one page of the current listing. Page 1 shows the full-screen
// progress UI and replaces the grid; later pages append silently so the
// listing loads continuously like the Android app.
void SourceBrowseView::startFetch(Mode mode, int page)
{
    if (!m_source || m_watcher.isRunning()) return;

    m_mode = mode;
    m_currentPage = page;
    m_fullScreenLoad = (page == 1);
    if (page == 1) m_lastPageCount = -1; // fresh listing: clear the end marker

    SourceBase *src = m_source;
    QString query = m_currentQuery;
    QFuture<QList<Manga>> future;
    switch (mode) {
    case Mode::Popular:
        if (m_fullScreenLoad) m_statusLabel->setText(tr("Loading popular manga..."));
        future = QtConcurrent::run([src, page]() {
            return src->getPopularManga(page);
        });
        break;
    case Mode::Latest:
        if (m_fullScreenLoad) m_statusLabel->setText(tr("Loading latest updates..."));
        future = QtConcurrent::run([src, page]() {
            return src->getLatestUpdates(page);
        });
        break;
    case Mode::Search: {
        if (m_fullScreenLoad) m_statusLabel->setText(tr("Searching \"%1\"...").arg(query));
        // Only hand the filter array over when the user actually changed
        // something — plain searches keep the exact legacy call shape.
        const bool useFilters = filtersChanged();
        const QVariantList state = m_filterState;
        future = QtConcurrent::run([src, query, page, useFilters, state]() {
            if (useFilters) return src->getSearchManga(query, page, state);
            return src->getSearchManga(query, page);
        });
        break;
    }
    }

    if (m_fullScreenLoad) {
        m_progressBar->show();
        m_statusLabel->show();
        m_mangaListView->hide();
        m_popularBtn->setEnabled(false);
        m_latestBtn->setEnabled(false);
    } else {
        m_statusLabel->setText(tr("Loading more..."));
        m_statusLabel->show();
    }

    m_watcher.setFuture(future);
}

// Android-style continuous loading: fetch the next page when the grid is
// scrolled near its bottom, until a page comes back empty.
void SourceBrowseView::requestNextPage()
{
    if (!m_source || m_watcher.isRunning()) return;
    if (m_lastPageCount == 0) return; // end of listing reached

    startFetch(m_mode, m_currentPage + 1);
}

// Manual WebView session for the source's site: the user can solve bot
// challenges at their own pace; harvested cookies seed the shared jar (see
// WebViewDialog::done) and the current listing reloads with them.
void SourceBrowseView::onOpenSiteWebView()
{
    if (!m_source) return;

    WebViewDialog dialog(m_source->baseUrl(), this);
    dialog.exec();

    if (!m_watcher.isRunning()) {
        startFetch(m_mode, 1); // refresh the listing with the new cookies
    }
}

void SourceBrowseView::onMangaFetchFinished()
{
    QList<Manga> list = m_watcher.result();
    m_lastPageCount = list.size();

    if (m_fullScreenLoad) {
        m_progressBar->hide();
        // A source with nothing to browse can say so itself (URL-driven
        // sources: "paste a link in the search box")
        const QString hint = list.isEmpty() && m_source ? m_source->emptyListingHint() : QString();
        if (hint.isEmpty()) {
            m_statusLabel->hide();
        } else {
            m_statusLabel->setText(hint);
        }
        m_mangaListView->show();
        m_popularBtn->setEnabled(true);
        m_latestBtn->setEnabled(m_source ? m_source->supportsLatest() : true);
        qDebug() << "SourceBrowseView: Successfully loaded and populated" << list.size() << "manga items into grid view.";
        m_mangaListView->populateManga(list);
    } else {
        m_statusLabel->hide();
        m_mangaListView->appendManga(list);
        qDebug() << "SourceBrowseView: Appended" << list.size() << "manga items (page" << m_currentPage << ").";
    }

    // Auto-fill: if the loaded items don't fill the screen enough to allow
    // scrolling (e.g. Madara sources with small 12-item pages on high-res displays),
    // automatically request the next page so the viewport is populated.
    if (list.size() > 0) {
        QTimer::singleShot(100, this, [this]() {
            if (m_lastPageCount > 0 && m_mangaListView && m_mangaListView->shouldFetchMore()) {
                requestNextPage();
            }
        });
    }
}
