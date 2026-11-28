#include "MangaListView.h"
#include "MangaCoverCard.h"
#include <QVBoxLayout>
#include <QResizeEvent>
#include <QScrollBar>

MangaListView::MangaListView(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
}

void MangaListView::setupUi()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setStyleSheet("background-color: transparent;");

    m_contentWidget = new QWidget();
    m_contentWidget->setStyleSheet("background-color: transparent;");

    m_gridLayout = new QGridLayout(m_contentWidget);
    m_gridLayout->setSpacing(15);
    m_gridLayout->setContentsMargins(15, 15, 15, 15);
    m_gridLayout->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    m_scrollArea->setWidget(m_contentWidget);
    mainLayout->addWidget(m_scrollArea);

    // Continuous loading: notify the browse view when the grid is
    // scrolled near its bottom edge
    connect(m_scrollArea->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        QScrollBar *bar = m_scrollArea->verticalScrollBar();
        if (bar->maximum() - value < 200) {
            emit bottomReached();
        }
    });
}

void MangaListView::populateManga(const QList<Manga>& mangaList)
{
    // Clear existing cards. Deferred: a card's click handler may be running
    // right now (click -> onMangaSelected), so synchronous deletion would
    // leave the sender dangling.
    for (MangaCoverCard *card : m_cards)
        card->deleteLater();
    m_cards.clear();

    m_mangaList = mangaList;

    for (const Manga& manga : m_mangaList) {
        MangaCoverCard *card = new MangaCoverCard(manga, 0, 0, QString(), 0, m_contentWidget);
        connect(card, &MangaCoverCard::clicked, this, &MangaListView::mangaSelected);
        m_cards.append(card);
    }

    updateGridLayout();
}

void MangaListView::appendManga(const QList<Manga>& mangaList)
{
    m_mangaList.append(mangaList);

    for (const Manga& manga : mangaList) {
        MangaCoverCard *card = new MangaCoverCard(manga, 0, 0, QString(), 0, m_contentWidget);
        connect(card, &MangaCoverCard::clicked, this, &MangaListView::mangaSelected);
        m_cards.append(card);
    }

    updateGridLayout();
}

bool MangaListView::shouldFetchMore() const
{
    if (m_cards.isEmpty()) return false;
    QScrollBar *bar = m_scrollArea->verticalScrollBar();
    return (bar->maximum() < 200);
}

void MangaListView::updateGridLayout()
{
    // Remove all layout items without deleting the actual card widgets
    QLayoutItem *item;
    while ((item = m_gridLayout->takeAt(0)) != nullptr) {
        delete item;
    }

    int cardWidth = 145; // Card width + spacing estimate
    int availableWidth = m_scrollArea->viewport()->width();
    if (availableWidth <= 0) availableWidth = width(); // Fallback

    int columns = qMax(1, availableWidth / cardWidth);

    for (int i = 0; i < m_cards.size(); ++i) {
        int row = i / columns;
        int col = i % columns;
        m_gridLayout->addWidget(m_cards[i], row, col);
    }
}

void MangaListView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateGridLayout();
}

void MangaListView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        emit backRequested();
    } else {
        QWidget::mousePressEvent(event);
    }
}
