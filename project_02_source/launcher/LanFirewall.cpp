#include "LanFirewall.hpp"
#include "discovery/Discovery.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QTimer>
#include <qt_windows.h>
#include <netfw.h>
#include <shellapi.h>
#include <wrl/client.h>
#include <array>
#include <memory>
#include <utility>

namespace sn {
namespace {
using Microsoft::WRL::ComPtr;

enum Result { Ready, Failed, NeedsRules, PrivateRequired, PolicyBlocks };

class Apartment {
public:
    Apartment() : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~Apartment() { if (SUCCEEDED(result_)) CoUninitialize(); }
    bool available() const { return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE; }
private:
    HRESULT result_;
};

struct BstrDeleter {
    void operator()(OLECHAR* value) const { SysFreeString(value); }
};
using Bstr = std::unique_ptr<OLECHAR, BstrDeleter>;

Bstr bstr(const QString& text)
{
    return Bstr(SysAllocString(reinterpret_cast<const wchar_t*>(text.utf16())));
}

bool equals(INetFwRule& rule, HRESULT (STDMETHODCALLTYPE INetFwRule::*getter)(BSTR*),
            const QString& expected)
{
    BSTR raw = nullptr;
    const auto outcome = (rule.*getter)(&raw);
    const Bstr value(raw);
    return SUCCEEDED(outcome) && value
        && QString::fromWCharArray(value.get()).compare(expected, Qt::CaseInsensitive) == 0;
}

Result firewall(quint16 port, bool install)
{
    const Apartment apartment;
    ComPtr<INetFwPolicy2> policy;
    if (!apartment.available()
        || FAILED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&policy))))
        return Failed;
    long profiles = 0;
    if (FAILED(policy->get_CurrentProfileTypes(&profiles)))
        return Failed;
    if (!(profiles & NET_FW_PROFILE2_PRIVATE))
        return PrivateRequired;
    NET_FW_MODIFY_STATE modifyState{};
    VARIANT_BOOL firewallEnabled = VARIANT_FALSE;
    VARIANT_BOOL blockAll = VARIANT_FALSE;
    if (FAILED(policy->get_LocalPolicyModifyState(&modifyState))
        || FAILED(policy->get_FirewallEnabled(NET_FW_PROFILE2_PRIVATE, &firewallEnabled))
        || FAILED(policy->get_BlockAllInboundTraffic(NET_FW_PROFILE2_PRIVATE, &blockAll)))
        return Failed;
    if (firewallEnabled != VARIANT_TRUE || blockAll == VARIANT_TRUE
        || modifyState == NET_FW_MODIFY_STATE_INBOUND_BLOCKED)
        return PolicyBlocks;

    ComPtr<INetFwRules> rules;
    if (FAILED(policy->get_Rules(&rules)))
        return Failed;
    const auto path = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    const auto id = QCryptographicHash::hash(path.toCaseFolded().toUtf8(), QCryptographicHash::Sha256).toHex().left(24);
    const auto subnet = QStringLiteral("LocalSubnet");
    const auto interfaces = QStringLiteral("Lan,Wireless");
    const auto udpPorts = QStringLiteral("%1-%2").arg(firstDiscoveryPort).arg(lastDiscoveryPort);
    const std::array entries{
        std::pair{NET_FW_IP_PROTOCOL_TCP, QString::number(port)},
        std::pair{NET_FW_IP_PROTOCOL_UDP, udpPorts}
    };
    for (const auto& [protocol, ports] : entries) {
        const auto name = bstr(QStringLiteral("SecureNote LAN %1 %2 %3")
                              .arg(QString::fromLatin1(id)).arg(protocol).arg(ports));
        ComPtr<INetFwRule> rule;
        if (SUCCEEDED(rules->Item(name.get(), &rule))) {
            long actualProtocol = 0, actualProfiles = 0;
            NET_FW_RULE_DIRECTION direction{};
            NET_FW_ACTION action{};
            VARIANT_BOOL enabled{}, edge{};
            if (!equals(*rule.Get(), &INetFwRule::get_ApplicationName, path)
                || !equals(*rule.Get(), &INetFwRule::get_LocalPorts, ports)
                || !equals(*rule.Get(), &INetFwRule::get_RemoteAddresses, subnet)
                || !(equals(*rule.Get(), &INetFwRule::get_InterfaceTypes, interfaces)
                     || equals(*rule.Get(), &INetFwRule::get_InterfaceTypes, QStringLiteral("Wireless,Lan")))
                || FAILED(rule->get_Protocol(&actualProtocol)) || actualProtocol != protocol
                || FAILED(rule->get_Profiles(&actualProfiles)) || actualProfiles != NET_FW_PROFILE2_PRIVATE
                || FAILED(rule->get_Direction(&direction)) || direction != NET_FW_RULE_DIR_IN
                || FAILED(rule->get_Action(&action)) || action != NET_FW_ACTION_ALLOW
                || FAILED(rule->get_Enabled(&enabled)) || enabled != VARIANT_TRUE
                || FAILED(rule->get_EdgeTraversal(&edge)) || edge != VARIANT_FALSE)
                return PolicyBlocks;
            continue;
        }
        if (modifyState == NET_FW_MODIFY_STATE_GP_OVERRIDE)
            return PolicyBlocks;
        if (!install)
            return NeedsRules;
        if (FAILED(CoCreateInstance(__uuidof(NetFwRule), nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&rule)))
            || FAILED(rule->put_Name(name.get()))
            || FAILED(rule->put_ApplicationName(bstr(path).get()))
            || FAILED(rule->put_Protocol(protocol))
            || FAILED(rule->put_LocalPorts(bstr(ports).get()))
            || FAILED(rule->put_RemoteAddresses(bstr(subnet).get()))
            || FAILED(rule->put_InterfaceTypes(bstr(interfaces).get()))
            || FAILED(rule->put_Profiles(NET_FW_PROFILE2_PRIVATE))
            || FAILED(rule->put_Direction(NET_FW_RULE_DIR_IN))
            || FAILED(rule->put_Action(NET_FW_ACTION_ALLOW))
            || FAILED(rule->put_EdgeTraversal(VARIANT_FALSE))
            || FAILED(rule->put_Enabled(VARIANT_TRUE))
            || FAILED(rules->Add(rule.Get())))
            return Failed;
    }
    return Ready;
}

QString firewallMessage(Result result)
{
    switch (result) {
    case Ready: return {};
    case PrivateRequired:
        return QStringLiteral("Windows chưa có mạng Private đang hoạt động. Trên mạng tin cậy, chọn Private trong Cài đặt mạng rồi nhấn Host LAN.");
    case PolicyBlocks:
        return QStringLiteral("Chính sách Windows Firewall không cho phép Host LAN. Nếu đây là máy được quản lý, hãy liên hệ quản trị viên.");
    default:
        return QStringLiteral("Không xác minh được quy tắc Windows Firewall. Hãy thử lại hoặc liên hệ quản trị viên.");
    }
}
}

int configureLanFirewall(quint16 port)
{
    if (port < firstLanPort || port > lastLanPort)
        return Failed;
    return firewall(port, true);
}

void checkLanFirewall(quint16 port, QObject* owner, std::function<void(QString)> done)
{
    const auto result = firewall(port, false);
    if (result != NeedsRules) {
        done(firewallMessage(result));
        return;
    }
    const auto path = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
    const auto arguments = QStringLiteral("--configure-lan-firewall %1").arg(port).toStdWString();
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.lpVerb = L"runas";
    info.lpFile = path.c_str();
    info.lpParameters = arguments.c_str();
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info) || !info.hProcess) {
        done(QStringLiteral("Windows chưa cấp quyền cấu hình Firewall. Nhấn Host LAN để thử lại và chấp thuận yêu cầu của Windows."));
        return;
    }
    auto process = std::shared_ptr<void>(info.hProcess, CloseHandle);
    auto* poll = new QTimer(owner);
    QObject::connect(poll, &QTimer::timeout, owner, [poll, process, port, done = std::move(done)] {
        if (WaitForSingleObject(process.get(), 0) == WAIT_TIMEOUT)
            return;
        poll->stop();
        poll->deleteLater();
        done(firewallMessage(firewall(port, false)));
    });
    poll->start(150);
}
}
