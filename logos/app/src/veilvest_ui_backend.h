#pragma once

#include <QTimer>
#include <QVariantMap>

#include "rep_veilvest_ui_source.h"
#include "logos_module_context.h"

// The Veilvest view's backend, run as the core module veilvest_ui_backend. It forwards every action
// to veilvest_module (which holds the wallet and plans, proves and sends) and keeps the view's
// state. Calls are asynchronous: reads with a short timeout, sends with one long enough for local
// proving and inclusion.
class VeilvestUiBackend : public VeilvestUiSimpleSource, public LogosModuleContext {
public:
    VeilvestUiBackend();

    void connectWallet(QString password) override;
    void refresh() override;
    void claimPublic(QString schedule, QString beneficiary, QString amount, QString holding,
                     bool openHolding) override;
    void claimPrivate(QString schedule, QString beneficiary, QString amount, QString privateAccount,
                      bool openHolding) override;

private:
    bool beginSend(const QString& stage);
    void finishSend(const QString& kind, QVariantMap result);
    void refreshPrivateBalances(const QVariantList& accounts);

    QTimer m_progressTimer;
};
