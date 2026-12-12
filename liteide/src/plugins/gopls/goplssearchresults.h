#ifndef GOPLSSEARCHRESULTS_H
#define GOPLSSEARCHRESULTS_H

#include "litefindapi/litefindapi.h"
#include <QJsonArray>

class GoplsSearchResults : public LiteApi::IFileSearch
{
    Q_OBJECT
public:
    GoplsSearchResults(LiteApi::IEditorManager *editors, QObject *parent);
    virtual QString mimeType() const;
    virtual QString displayName() const;
    virtual QWidget *widget() const;
    virtual void start();
    virtual void cancel();
    virtual void activate();
    virtual QString searchText() const;
    virtual bool replaceMode() const;
    virtual bool readOnly() const;
    virtual bool canCancel() const;
    virtual void setSearchInfo(const QString &, const QString &, const QString &);

    void setReplaceMode(bool replaceMode, bool readOnly);
    void showLocations(const QString &title, const QString &searchText, const QJsonArray &locations,
                       bool replaceMode = false, bool readOnly = true);

private:
    LiteApi::IEditorManager *m_editors;
    QString m_title;
    QString m_searchText;
    bool m_replaceMode;
    bool m_readOnly;
};

#endif // GOPLSSEARCHRESULTS_H
