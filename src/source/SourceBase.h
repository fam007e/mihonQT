#ifndef SOURCEBASE_H
#define SOURCEBASE_H

#include <QString>
#include <QList>
#include <QVariant>
#include <QObject> // Inherit from QObject for signals/slots and QJSEngine integration

// Forward declarations for models
#include "model/Manga.h" // complete type: the filter-override default body
                         // below forwards a QList<Manga> by value
class Chapter; // From src/model/Chapter.h
#include "model/SChapter.h" // Include the correct SChapter definition
#include "model/SPage.h"

class SourceBase : public QObject
{
    Q_OBJECT
public:
    explicit SourceBase(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~SourceBase() = default;

    virtual QString name() const = 0;
    virtual long id() const = 0;
    virtual QString lang() const = 0;
    virtual QString baseUrl() const = 0;
    virtual bool supportsLatest() const = 0;

    // Browse related (page is 1-based; implementations must support
    // incremental paging so the browse view can load continuously)
    virtual QList<Manga> getPopularManga(int page) = 0;
    virtual QList<Manga> getLatestUpdates(int page) = 0;
    virtual QList<Manga> getSearchManga(const QString& query, int page) = 0;

    // Advanced filter contract (optional, mirrors Mihon's filter list):
    // an extension may expose getFilterList() — an array of filter
    // descriptors, each an object with at least { type, name } — and accept a
    // third `filters` argument on getSearchManga carrying the current states
    // in the same order. Desktop defaults return no filters and forward plain
    // searches; JS tolerates the extra argument, so older extensions are
    // unaffected.
    virtual QVariantList getFilterList() { return {}; }
    virtual QList<Manga> getSearchManga(const QString& query, int page,
                                        const QVariantList& filterState)
    {
        Q_UNUSED(filterState);
        return getSearchManga(query, page);
    }

    // Manga details related
    virtual Manga getMangaDetails(const Manga& manga) = 0;

    // Chapters
    virtual QList<SChapter> getChapterList(const Manga& manga) = 0;

    // Reader pages of a chapter: image URL plus the request headers the
    // source insists on (see SPage).
    virtual QList<SPage> getPageList(const Chapter& chapter) = 0;

    // Turns a page that came back lazy (see SPage) into a downloadable one.
    // Called right before each such page is requested; the default returns
    // the page as it is.
    virtual SPage resolvePageUrl(const SPage& page, const Chapter& chapter)
    {
        Q_UNUSED(chapter);
        return page;
    }

    // Optional one-liner shown when a browse listing comes back empty — for
    // sources with nothing to browse (URL-driven: "paste a link in the search
    // box"). Empty means no hint.
    virtual QString emptyListingHint() const { return QString(); }

signals:
    // Can add signals here for progress, errors, etc.
};

#endif // SOURCEBASE_H
