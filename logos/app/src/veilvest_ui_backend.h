#pragma once

#include <functional>

#include <QElapsedTimer>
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

    void previewClaim(QString schedule, QString beneficiary, QString amount, QString holding) override;
    void previewBatch(QString creator, QString source, QString csv) override;
    void previewCancel(QString schedule, QString authority) override;
    void createBatch(QString creator, QString source, QString csv) override;
    void cancel(QString schedule, QString authority, qlonglong untilMs) override;
    void clearPreview() override;

private:
    // Runs `send` with the module's dry run on; the outcome becomes previewJson.
    void preview(const QString& kind, std::function<void(std::function<void(QVariantMap)>)> send);
    bool beginSend(const QString& stage);
    void finishSend(const QString& kind, QVariantMap result);
    void refreshPrivateBalances(const QVariantList& accounts);

    QTimer m_progressTimer;
    QElapsedTimer m_sendClock;  // from the click that started a send to its result
};
