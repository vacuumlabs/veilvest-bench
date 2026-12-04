#include "veilvest_ui_backend.h"

#include <QJsonDocument>
#include <QPointer>

#include "logos_sdk.h"

namespace {

// Reads answer in seconds; a send includes waiting for its block (about a minute) and, for a
// private claim, proving on this machine (minutes). The wallet itself gives up after 40 blocks.
const Timeout kReadTimeout(120000);
const Timeout kSendTimeout(45 * 60 * 1000);

QString toJson(const QVariant& value) {
    return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
}

bool isOk(const QVariantMap& result) {
    return result.value("status").toString() == "ok";
}

QString errorOf(const QVariantMap& result) {
    const QString error = result.value("error").toString();
    return error.isEmpty() ? QStringLiteral("backend_error") : error;
}

}  // namespace

VeilvestUiBackend::VeilvestUiBackend() {
    m_progressTimer.setInterval(1000);
    QObject::connect(&m_progressTimer, &QTimer::timeout, [this]() { setProgressSeconds(progressSeconds() + 1); });
}

void VeilvestUiBackend::connectWallet(QString password) {
    if (busy()) return;
    setBusy(true);
    setLastError(QString());
    QPointer<VeilvestUiBackend> self(this);
    modules().veilvest_module.connectAsync(password, [self](QVariantMap result) {
        if (!self) return;
        self->setBusy(false);
        if (!isOk(result)) {
            self->setConnected(false);
            self->setLastError(errorOf(result));
            return;
        }
        self->setConnected(true);
        self->refresh();
    }, kReadTimeout);
}

void VeilvestUiBackend::refresh() {
    // While a send runs the module is busy with it; the view keeps the last state until it ends.
    if (!connected() || busy()) return;
    QPointer<VeilvestUiBackend> self(this);
    auto& module = modules().veilvest_module;
    module.programInfoAsync([self](QVariantMap result) {
        if (self && isOk(result)) self->setDeploymentJson(toJson(result));
    }, kReadTimeout);
    module.chainTimeAsync([self](QVariantMap result) {
        if (self && isOk(result)) self->setChainJson(toJson(result));
    }, kReadTimeout);
    module.accountsAsync([self](QVariantMap result) {
        if (!self || !isOk(result)) return;
        const QVariantList accounts = result.value("accounts").toList();
        self->setAccountsJson(toJson(accounts));
        self->refreshPrivateBalances(accounts);
    }, kReadTimeout);
    module.listSchedulesAsync(QStringLiteral("creator"), [self](QVariantMap result) {
        if (self && isOk(result)) self->setCreatorSchedulesJson(toJson(result.value("schedules")));
    }, kReadTimeout);
    module.listSchedulesAsync(QStringLiteral("beneficiary"), [self](QVariantMap result) {
        if (!self) return;
        if (isOk(result)) {
            self->setBeneficiarySchedulesJson(toJson(result.value("schedules")));
        } else {
            self->setLastError(errorOf(result));
        }
    }, kReadTimeout);
}

void VeilvestUiBackend::refreshPrivateBalances(const QVariantList& accounts) {
    QPointer<VeilvestUiBackend> self(this);
    for (const QVariant& entry : accounts) {
        const QVariantMap account = entry.toMap();
        if (account.value("isPublic").toBool()) continue;
        const QString id = account.value("id").toString();
        modules().veilvest_module.privateBalanceAsync(id, [self, id](QVariantMap result) {
            if (!self || !isOk(result)) return;
            QVariantMap balances = QJsonDocument::fromJson(self->privateBalancesJson().toUtf8()).toVariant().toMap();
            balances.insert(id, result.value("balance"));
            self->setPrivateBalancesJson(toJson(balances));
        }, kReadTimeout);
    }
}

bool VeilvestUiBackend::beginSend(const QString& stage) {
    if (!connected() || busy()) return false;
    setBusy(true);
    setLastError(QString());
    setProgressStage(stage);
    setProgressSeconds(0);
    m_progressTimer.start();
    m_sendClock.start();
    return true;
}

void VeilvestUiBackend::finishSend(const QString& kind, QVariantMap result) {
    m_progressTimer.stop();
    setBusy(false);
    // Proving (for a private claim), submitting and waiting for the block, as the user waited.
    result.insert("elapsedMs", m_sendClock.elapsed());
    if (isOk(result)) {
        result.insert("kind", kind);
        setLastTxJson(toJson(result));
        setProgressStage(QStringLiteral("done"));
    } else {
        setLastError(errorOf(result));
        setProgressStage(QStringLiteral("error"));
        // A send that was submitted but not seen in a block still has an id worth showing.
        if (result.contains("transactionId")) {
            result.insert("kind", kind);
            setLastTxJson(toJson(result));
        }
    }
    refresh();
}

void VeilvestUiBackend::claimPublic(QString schedule, QString beneficiary, QString amount, QString holding,
                                    bool openHolding) {
    if (!beginSend(QStringLiteral("submitting"))) return;
    setPreviewJson(QString());
    QPointer<VeilvestUiBackend> self(this);
    modules().veilvest_module.claimAsync(beneficiary, schedule, QVariant(amount), holding, openHolding,
                                         [self](QVariantMap result) {
                                             if (self) self->finishSend(QStringLiteral("claim_public"), result);
                                         },
                                         kSendTimeout);
}

void VeilvestUiBackend::claimPrivate(QString schedule, QString beneficiary, QString amount, QString privateAccount,
                                     bool openHolding) {
    if (privateAccount.isEmpty()) {
        setLastError(QStringLiteral("invalid_request"));
        return;
    }
    if (!beginSend(QStringLiteral("proving"))) return;
    setPreviewJson(QString());
    QPointer<VeilvestUiBackend> self(this);
    modules().veilvest_module.claimAsync(beneficiary, schedule, QVariant(amount), privateAccount, openHolding,
                                         [self](QVariantMap result) {
                                             if (self) self->finishSend(QStringLiteral("claim_private"), result);
                                         },
                                         kSendTimeout);
}

void VeilvestUiBackend::preview(const QString& kind, std::function<void(std::function<void(QVariantMap)>)> send) {
    if (!connected() || busy()) return;
    setBusy(true);
    setLastError(QString());
    setPreviewJson(toJson(QVariantMap{{"kind", kind}, {"pending", true}}));
    QPointer<VeilvestUiBackend> self(this);
    // The module's dry run applies to its next send method only, even one refused before sending.
    modules().veilvest_module.dryRunAsync(true, [self, kind, send](QVariantMap armed) {
        if (!self) return;
        if (!isOk(armed)) {
            self->setBusy(false);
            self->setPreviewJson(toJson(QVariantMap{{"kind", kind}, {"error", errorOf(armed)}}));
            return;
        }
        send([self, kind](QVariantMap result) {
            if (!self) return;
            self->setBusy(false);
            if (!isOk(result)) {
                self->setPreviewJson(toJson(QVariantMap{{"kind", kind}, {"error", errorOf(result)}}));
                return;
            }
            result.insert("kind", kind);
            // A dry run that applies has an empty revert reason.
            if (!result.value("revertReason").toString().isEmpty()) result.insert("error", "would_revert");
            self->setPreviewJson(toJson(result));
        });
    }, kReadTimeout);
}

void VeilvestUiBackend::clearPreview() {
    if (!busy()) setPreviewJson(QString());
}

void VeilvestUiBackend::previewClaim(QString schedule, QString beneficiary, QString amount, QString holding) {
    preview(QStringLiteral("claim_public"), [this, schedule, beneficiary, amount, holding](auto done) {
        modules().veilvest_module.claimAsync(beneficiary, schedule, QVariant(amount), holding, false, done,
                                             kReadTimeout);
    });
}

void VeilvestUiBackend::previewBatch(QString creator, QString source, QString csv) {
    preview(QStringLiteral("create_batch"), [this, creator, source, csv](auto done) {
        modules().veilvest_module.createBatchAsync(creator, source, QString(), csv, done, kReadTimeout);
    });
}

void VeilvestUiBackend::previewCancel(QString schedule, QString authority) {
    preview(QStringLiteral("cancel"), [this, schedule, authority](auto done) {
        modules().veilvest_module.cancelAsync(authority, schedule, 0, done, kReadTimeout);
    });
}

void VeilvestUiBackend::createBatch(QString creator, QString source, QString csv) {
    if (!beginSend(QStringLiteral("submitting"))) return;
    setPreviewJson(QString());
    QPointer<VeilvestUiBackend> self(this);
    modules().veilvest_module.createBatchAsync(creator, source, QString(), csv, [self](QVariantMap result) {
        if (self) self->finishSend(QStringLiteral("create_batch"), result);
    }, kSendTimeout);
}

void VeilvestUiBackend::cancel(QString schedule, QString authority, qlonglong untilMs) {
    if (!beginSend(QStringLiteral("submitting"))) return;
    setPreviewJson(QString());
    QPointer<VeilvestUiBackend> self(this);
    modules().veilvest_module.cancelAsync(authority, schedule, untilMs, [self](QVariantMap result) {
        if (self) self->finishSend(QStringLiteral("cancel"), result);
    }, kSendTimeout);
}
