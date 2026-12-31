// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once


#include <QString>
#include <QtContainerFwd>

#include <memory>

class QSettings;

constexpr auto optionRaisedLimits = "raised_item_limits";

struct TabProperties {
    QString name;
    QString iconName;
    // The limit of a tab is the larger of maxItemCount (or the default limit)
    // and raisedLimit, the number of items an import needed.
    int maxItemCount = 0;
    int raisedLimit = 0; // saved separately, see Tabs::saveRaisedLimits()
    bool storeItems = true;
    int encryptedExpireSeconds = 0;
};

class Tabs
{
public:
    Tabs();
    ~Tabs();

    Tabs(const Tabs &other);
    Tabs &operator=(const Tabs &other);
    Tabs(Tabs &&) noexcept = default;
    Tabs &operator=(Tabs &&) noexcept = default;

    TabProperties tabProperties(const QString &name) const;
    void setTabProperties(const TabProperties &tabProperties);

    void save(QSettings *settings, const QStringList &tabs);

    /// Save only the limits raised by import. These are not exported.
    void saveRaisedLimits(QSettings *settings, const QStringList &tabs) const;

private:
    struct PrivateData;
    std::unique_ptr<PrivateData> m_data;
};
