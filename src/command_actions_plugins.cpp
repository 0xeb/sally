// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common/OperationOutcome.h"
#include "command_actions_plugins.h"
#include "command_actions_native.h"
#include "command_actions_resources.h"
#include "common/commands/PluginActionBridgeMetadata.h"
#include "common/commands/PluginMenuActions.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <limits>
#include <new>
#include <optional>
#include <stdexcept>

namespace sally::commands
{
UINT PluginActionFocusMessage()
{
    static const UINT message = RegisterWindowMessageW(L"Sally.Commands.EditorReturn.V1");
    return message;
}
namespace
{
constexpr std::size_t MaximumTextUnits = 2 * 1024 * 1024;
std::atomic<std::uint64_t> NextWindowIdentity{1};
std::atomic<std::uint64_t> NextBridgeGeneration{1};
constexpr wchar_t EditorReturnRootProperty[] = L"Sally.Commands.EditorReturn.Root.V1";

template<class T> struct ProcessHeapAllocator
{
    using value_type = T;
    ProcessHeapAllocator() = default;
    template<class U> ProcessHeapAllocator(const ProcessHeapAllocator<U>&) {}
    T* allocate(std::size_t count)
    {
        if (count > (std::numeric_limits<std::size_t>::max)() / sizeof(T)) throw std::bad_alloc();
        auto memory = HeapAlloc(GetProcessHeap(), 0, count * sizeof(T));
        if (!memory) throw std::bad_alloc();
        return static_cast<T*>(memory);
    }
    void deallocate(T* memory, std::size_t) { HeapFree(GetProcessHeap(), 0, memory); }
    template<class U> bool operator==(const ProcessHeapAllocator<U>&) const { return true; }
    template<class U> bool operator!=(const ProcessHeapAllocator<U>&) const { return false; }
};

std::uint64_t NextIdentity(std::atomic<std::uint64_t>& counter)
{
    auto value = counter.load();
    while (value && value != (std::numeric_limits<std::uint64_t>::max)())
        if (counter.compare_exchange_weak(value, value + 1))
            return value;
    return 0;
}

template<class T> bool Header(const T* value)
{
    return value && value->Size >= sizeof(T) && value->Version == SALLY_ACTIONS_ABI_V1;
}

// Subclass lifetime proves this is the same focused child after the modal
// loop; IsWindow alone could focus an unrelated child that reused its HWND.
struct PaletteFocusWindow
{
    HWND Owner = nullptr, Focus = nullptr;
    bool Alive = false;
    explicit PaletteFocusWindow(HWND owner) : Owner(owner), Focus(GetFocus())
    {
        if (Focus && (Focus == Owner || IsChild(Owner, Focus)))
            Alive = SetWindowSubclass(Focus, Procedure, reinterpret_cast<UINT_PTR>(this), reinterpret_cast<DWORD_PTR>(this)) != FALSE;
    }
    ~PaletteFocusWindow()
    {
        if (Alive) RemoveWindowSubclass(Focus, Procedure, reinterpret_cast<UINT_PTR>(this));
    }
    void Restore() const
    {
        if (Alive && IsWindowEnabled(Owner) && GetActiveWindow() == Owner && (Focus == Owner || IsChild(Owner, Focus))) SetFocus(Focus);
    }
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM low, LPARAM high, UINT_PTR id, DWORD_PTR data)
    {
        if (message == WM_NCDESTROY)
        {
            reinterpret_cast<PaletteFocusWindow*>(data)->Alive = false;
            RemoveWindowSubclass(window, Procedure, id);
        }
        return DefSubclassProc(window, message, low, high);
    }
};

bool OriginHeader(const SallyActionOriginV1* value)
{
    static_assert(offsetof(SallyActionOriginV1, InputModifiers) == SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE, "Frozen V1 origin prefix");
    return value && value->Version == SALLY_ACTIONS_ABI_V1 &&
        (value->Size == SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE || value->Size >= sizeof(SallyActionOriginV1));
}

bool IdentityText(SallyActionTextV1 value, std::wstring& text)
{
    if (value.Reserved || !value.Length || !value.Data || value.Length > MaximumTextUnits)
        return false;
    text.clear();
    text.reserve(value.Length);
    for (std::uint32_t i = 0; i < value.Length; ++i)
    {
        if (value.Data[i] > 127)
            return false;
        text.push_back(static_cast<wchar_t>(value.Data[i]));
    }
    return ValidIdentity(text);
}

bool ValidReason(const std::wstring& text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
        if (!text[i] || (text[i] >= 0xdc00 && text[i] <= 0xdfff))
            return false;
        else if (text[i] >= 0xd800 && text[i] <= 0xdbff)
        {
            if (++i == text.size() || text[i] < 0xdc00 || text[i] > 0xdfff)
                return false;
        }
    return true;
}

SallyActionStatusV1 Status(DispatchResult result)
{
    switch (result)
    {
    case DispatchResult::Executed: return SALLY_ACTION_OK;
    case DispatchResult::Queued: return SALLY_ACTION_QUEUED;
    case DispatchResult::Unavailable: return SALLY_ACTION_UNAVAILABLE;
    case DispatchResult::StaleOrigin: return SALLY_ACTION_STALE_ORIGIN;
    case DispatchResult::MissingAction: return SALLY_ACTION_MISSING;
    case DispatchResult::WrongThread: return SALLY_ACTION_WRONG_THREAD;
    case DispatchResult::Quiescing: return SALLY_ACTION_QUIESCING;
    }
    return SALLY_ACTION_INTERNAL_ERROR;
}

std::uint64_t Cookie(WPARAM low, LPARAM high)
{
    return static_cast<std::uint32_t>(low) | (static_cast<std::uint64_t>(static_cast<std::uint32_t>(high)) << 32);
}
}

struct NativePluginActionService::Impl : std::enable_shared_from_this<Impl>
{
    enum class Phase { Connecting, Serving, Paused, Failed, Disconnected };
    struct Connection;
    struct Endpoint;
    struct PendingActivation
    {
        Origin Source;
        std::uint64_t Ticket;
        HWND Root = nullptr;
        std::uintptr_t RootMarker = 0;
    };
    struct Window : std::enable_shared_from_this<Window>
    {
        std::shared_ptr<Impl> Owner;
        HWND Handle = nullptr;
        std::uint32_t Thread = 0;
        std::uint64_t Cookie = 0;
        UINT_PTR Subclass = 0;
        std::atomic<bool> Dead{false};
        std::map<std::uint64_t, std::shared_ptr<Connection>> Connections;
        std::set<std::uint64_t> Endpoints;
        std::optional<PendingActivation> Activation; // protected by Service.Mutex
    };
    struct Connection
    {
        std::wstring Owner;
        std::wstring DisplayName;
        HMODULE Module = nullptr;
        std::shared_ptr<PluginActionLifetime> Lifetime;
        TargetPoster PostTarget;
        std::uint64_t Id = 0;
        std::uint32_t Thread = 0;
        std::atomic<Phase> Status{Phase::Connecting};
        std::atomic<std::uint64_t> Generation{0};
        std::atomic<bool> DynamicPending{false};
        std::atomic<bool> DynamicRejected{false};
        std::atomic<std::size_t> ActivePanelCommands{0};
        std::shared_ptr<const PluginActionMetadata> Declared;
        std::set<std::wstring> StaticActions;
        SallyActionPluginV1 Plugin{};
        bool Connected = false;
        bool Builtin = false;
    };
    struct PendingDestination
    {
        std::uint64_t Connection;
        sally::tabs::OperationDestination Value;
    };
    std::map<std::uint64_t, PendingDestination> DestinationRequests;
    std::uint64_t NextDestination = 1;
    struct Endpoint
    {
        std::shared_ptr<Connection> Owner;
        std::shared_ptr<Window> Target;
        SallyActionEndpointV1 Callbacks{};
        std::uint64_t Id = 0;
        std::atomic<bool> Closing{false};
        std::atomic<std::size_t> ActiveCallbacks{0};
        std::uint64_t Notified = 0; // owner thread only
        bool PaletteActive = false; // owner thread only; ActiveCallbacks gates drain
        HWND PaletteWindow = nullptr;
        Origin PaletteOrigin;
        std::vector<std::wstring> PaletteRecents;
    };
    struct Directory
    {
        std::mutex Mutex;
        std::map<std::uint64_t, std::weak_ptr<Impl>, std::less<std::uint64_t>,
            ProcessHeapAllocator<std::pair<const std::uint64_t, std::weak_ptr<Impl>>>> Services;
    };
    struct PendingMetadata
    {
        std::shared_ptr<Connection> Owner;
        std::uint64_t Generation = 0;
        PluginActionMetadata Metadata;
    };
    struct PendingMainMenu
    {
        std::uint64_t Connection = 0, Generation = 0, Expires = 0;
        MainMenuCapture Capture;
        std::optional<MainPanelCapture> Panel;
    };
    struct PendingMainTarget
    {
        std::uint64_t Connection = 0, Generation = 0, Expires = 0;
        std::uint64_t LifetimeConnection = 0, LifetimeGeneration = 0;
        std::shared_ptr<const Origin> Source;
    };
    struct PendingEdit
    {
        std::shared_ptr<Endpoint> Target;
        Origin Source;
        std::wstring ActionId;
        HWND ReturnRoot = nullptr;
        std::uintptr_t RootMarker = 0;
    };
    struct BrokerOwner
    {
        std::shared_ptr<Impl> Service;
        bool Adopted = false;
    };

    const std::shared_ptr<ActionDispatcher> Dispatcher;
    const HWND Main;
    std::atomic<HWND> Broker{nullptr};
    const std::uint32_t MainThread = GetCurrentThreadId();
    const std::uint16_t Language;
    std::mutex Mutex;
    std::map<std::uint64_t, std::shared_ptr<Connection>> Connections;
    std::map<std::uint64_t, std::shared_ptr<Endpoint>> Endpoints;
    std::map<HWND, std::shared_ptr<Window>> Windows;
    std::map<std::uint64_t, PendingMetadata> Pending;
    std::shared_ptr<const SourcePublisher> Publisher;
    std::condition_variable PublicationDrained;
    std::size_t ActivePublications = 0;
    std::shared_ptr<const PalettePresenter> Palette;
    std::shared_ptr<const ShortcutEditor> Editor;
    std::shared_ptr<const EditorActivation> ActivationPresenter;
    std::map<std::uint64_t, PendingEdit> Edits;
    std::shared_ptr<const MainMenuTransport> MainMenus;
    std::map<std::uint64_t, PendingMainMenu> MainMenuRequests;
    std::map<std::uint64_t, PendingMainTarget> MainTargetRequests;
    std::uint64_t NextMainMenu = 1; // never reused, including cancellation
    std::uint64_t NextEdit = 1; // protected by Mutex; never reuse a ticket
    const MessagePoster Poster;
    bool Publishing = true;

    Impl(std::shared_ptr<ActionDispatcher> dispatcher, HWND main, SourcePublisher publisher, std::uint16_t language, MessagePoster poster)
        : Dispatcher(std::move(dispatcher)), Main(main), Language(language),
          Publisher(std::make_shared<const SourcePublisher>(std::move(publisher))), Poster(std::move(poster)) {}

    bool PublishSource(const PluginActionSource& source)
    {
        struct Publication
        {
            Impl& Service;
            std::shared_ptr<const SourcePublisher> Callback;
            ~Publication()
            {
                if (!Callback) return;
                Callback.reset(); // Destroy captures before advertising a drain.
                {
                    std::lock_guard<std::mutex> lock(Service.Mutex);
                    --Service.ActivePublications;
                }
                Service.PublicationDrained.notify_all();
            }
        } publication{*this, {}};
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (!Publishing || !Publisher || !*Publisher) return false;
            publication.Callback = Publisher;
            ++ActivePublications;
        }
        return (*publication.Callback)(source);
    }

    bool Post(HWND window, UINT message, WPARAM low, LPARAM high) const
    {
        try { return Poster ? Poster(window, message, low, high) : PostMessageW(window, message, low, high) != FALSE; }
        catch (...) { return false; }
    }

    bool Wake(HWND window, UINT message, std::uint64_t cookie) const
    {
        return Post(window, message, static_cast<WPARAM>(static_cast<std::uint32_t>(cookie)),
            static_cast<LPARAM>(static_cast<std::uint32_t>(cookie >> 32)));
    }

    static LRESULT CALLBACK BrokerProc(HWND window, UINT message, WPARAM low, LPARAM high)
    {
        auto owner = reinterpret_cast<BrokerOwner*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE)
        {
            owner = static_cast<BrokerOwner*>(reinterpret_cast<CREATESTRUCTW*>(high)->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(owner));
            return TRUE;
        }
        if (!owner) return DefWindowProcW(window, message, low, high);
        const auto service = owner->Service;
        try
        {
            if (message == PluginActionMetadataMessage) { service->DeliverMetadata(); return 0; }
            if (message == PluginActionEditMessage) { service->DeliverEdit(Cookie(low, high)); return 0; }
            if (message == WM_CLOSE) { DestroyWindow(window); return 0; }
            if (message == WM_NCDESTROY)
            {
                service->Broker = nullptr;
                SetWindowLongPtrW(window, GWLP_USERDATA, 0);
                if (owner->Adopted) delete owner;
            }
        }
        catch (...) {}
        return DefWindowProcW(window, message, low, high);
    }

    void CreateBroker()
    {
        constexpr wchar_t name[] = L"Sally.NamedActionMetadataBroker.V1";
        WNDCLASSW type{};
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpfnWndProc = BrokerProc;
        type.lpszClassName = name;
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Unable to register the action metadata broker");
        auto owner = std::make_unique<BrokerOwner>();
        owner->Service = shared_from_this();
        Broker = CreateWindowExW(0, name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, owner.get());
        if (!Broker) throw std::runtime_error("Unable to create the action metadata broker");
        owner->Adopted = true;
        owner.release();
    }

    static Directory& Routes()
    {
        // Cleanup may run from the global plugin registry after ordinary static
        // destructors. The empty root lives on the process heap; map nodes and
        // callback state are removed on normal disconnect/window destruction.
        static auto* directory = []
        {
            void* memory = HeapAlloc(GetProcessHeap(), 0, sizeof(Directory));
            if (!memory) throw std::bad_alloc();
#pragma push_macro("new")
#undef new
            return new (memory) Directory;
#pragma pop_macro("new")
        }();
        return *directory;
    }

    template<class Callback> static SallyActionStatusV1 Route(std::uint64_t id, Callback callback) noexcept
    {
        try
        {
            std::shared_ptr<Impl> service;
            {
                auto& directory = Routes();
                std::lock_guard<std::mutex> lock(directory.Mutex);
                const auto found = directory.Services.find(id);
                if (found != directory.Services.end())
                    service = found->second.lock();
            }
            return service ? callback(*service) : SALLY_ACTION_QUIESCING;
        }
        catch (const std::bad_alloc&) { return SALLY_ACTION_OUT_OF_MEMORY; }
        catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
    }

    std::shared_ptr<Connection> Find(std::uint64_t id)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Connections.find(id);
        return found == Connections.end() ? nullptr : found->second;
    }

    std::shared_ptr<Endpoint> Find(std::uint64_t connection, std::uint64_t endpoint)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Endpoints.find(endpoint);
        return found == Endpoints.end() || found->second->Owner->Id != connection ? nullptr : found->second;
    }

    std::vector<std::shared_ptr<Endpoint>> Targets(std::uint64_t connection)
    {
        std::vector<std::shared_ptr<Endpoint>> targets;
        std::lock_guard<std::mutex> lock(Mutex);
        for (const auto& pair : Endpoints)
            if (pair.second->Owner->Id == connection)
                targets.push_back(pair.second);
        return targets;
    }

    bool Advance(const std::shared_ptr<Connection>& connection)
    {
        const auto next = NextIdentity(NextBridgeGeneration);
        if (next)
        {
            auto generation = connection->Generation.load();
            while (generation < next && !connection->Generation.compare_exchange_weak(generation, next)) {}
            return true;
        }
        connection->Status = Phase::Paused;
        connection->Lifetime->RetainUntilExit();
        return false;
    }

    SallyActionOriginV1 Abi(const Origin& origin, std::uint32_t extent = sizeof(SallyActionOriginV1)) const
    {
        SallyActionOriginV1 result{};
        result.Size = extent;
        result.Version = SALLY_ACTIONS_ABI_V1;
        result.Connection = origin.ProviderConnection;
        result.ConnectionGeneration = origin.ProviderGeneration;
        result.Endpoint = origin.Endpoint;
        result.EndpointGeneration = origin.EndpointGeneration;
        result.CatalogueGeneration = origin.CatalogueGeneration;
        result.BindingGeneration = origin.BindingGeneration;
        result.State.Size = sizeof(result.State);
        result.State.Version = SALLY_ACTIONS_ABI_V1;
        std::copy(origin.ProviderState.begin(), origin.ProviderState.end(), result.State.Values);
        result.Source = static_cast<std::uint32_t>(origin.Source);
        result.InputModifiers = origin.InputModifiers;
        return result;
    }

    bool Live(const std::shared_ptr<Endpoint>& endpoint, const Origin& origin) const
    {
        const auto current = Dispatcher->CaptureEndpoint(endpoint->Id, endpoint->Target->Thread);
        return !endpoint->Closing && !endpoint->Target->Dead && endpoint->Owner->Status == Phase::Serving &&
            current.Endpoint == origin.Endpoint && current.EndpointGeneration == origin.EndpointGeneration && current.Context == origin.Context &&
            origin.ProviderConnection == endpoint->Owner->Id && origin.ProviderGeneration == endpoint->Owner->Generation &&
            origin.FocusWindow == reinterpret_cast<std::uintptr_t>(endpoint->Target->Handle) && origin.FocusGeneration == endpoint->Target->Cookie &&
            GetCurrentThreadId() == endpoint->Target->Thread && IsWindow(endpoint->Target->Handle);
    }

    // DLL leases protect code mapping; this separate lease protects endpoint
    // UserData when a callback pumps a reentrant unregister on its owner thread.
    struct CallbackLease
    {
        Impl& Service;
        std::shared_ptr<Endpoint> Target;
        CallbackLease(Impl& service, const std::shared_ptr<Endpoint>& endpoint) : Service(service)
        {
            if (GetCurrentThreadId() == endpoint->Target->Thread && !endpoint->Closing && !endpoint->Target->Dead)
            {
                Target = endpoint;
                ++Target->ActiveCallbacks;
            }
        }
        ~CallbackLease()
        {
            if (!Target || --Target->ActiveCallbacks) return;
            try { Service.Cleanup(Target); }
            catch (...) {} // Keep the record if retirement cannot allocate.
        }
        explicit operator bool() const { return Target != nullptr; }
        CallbackLease(const CallbackLease&) = delete;
        CallbackLease& operator=(const CallbackLease&) = delete;
    };

    bool CaptureState(const std::shared_ptr<Endpoint>& endpoint, SallyActionStateV1& state)
    {
        CallbackLease callback(*this, endpoint);
        if (!callback) return false;
        state = {};
        state.Size = sizeof(state);
        state.Version = SALLY_ACTIONS_ABI_V1;
        try
        {
            return endpoint->Callbacks.Capture(endpoint->Callbacks.UserData, &state) == SALLY_ACTION_OK && Header(&state);
        }
        catch (...) { return false; }
    }

    bool Validate(const std::shared_ptr<Endpoint>& endpoint, const Origin& origin)
    {
        auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
        if (!lease || !Live(endpoint, origin))
            return false;
        SallyActionStateV1 state;
        if (!CaptureState(endpoint, state) || !Live(endpoint, origin))
            return false;
        return std::equal(origin.ProviderState.begin(), origin.ProviderState.end(), state.Values);
    }

    Availability Query(const std::shared_ptr<Endpoint>& endpoint, const Action& action, const Origin& origin)
    {
        auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
        if (!lease || !Live(endpoint, origin))
            return {};
        CallbackLease callback(*this, endpoint);
        if (!callback) return {};
        const auto& owner = endpoint->Owner;
        if ((owner->DynamicPending || owner->DynamicRejected) && !owner->StaticActions.count(action.Id))
            return {};
        const auto captured = Abi(origin, endpoint->Callbacks.CallbackOriginSize);
        std::vector<std::uint16_t> buffer;
        for (unsigned attempt = 0; attempt < 4; ++attempt)
        {
            SallyActionQueryV1 query{};
            query.Size = sizeof(query);
            query.Version = SALLY_ACTIONS_ABI_V1;
            query.Reason = buffer.empty() ? nullptr : buffer.data();
            query.ReasonCapacity = static_cast<std::uint32_t>(buffer.size());
            SallyActionStatusV1 status;
            try { status = endpoint->Callbacks.Query(endpoint->Callbacks.UserData, action.Adapter, &captured, &query); }
            catch (...) { return {}; }
            if (!Header(&query) || query.Reserved || (query.Flags & ~(SALLY_ACTION_AVAILABLE | SALLY_ACTION_CHECKED)) ||
                query.Reason != (buffer.empty() ? nullptr : buffer.data()) || query.ReasonCapacity != buffer.size() || query.ReasonLength > MaximumTextUnits ||
                !Validate(endpoint, origin))
                return {};
            if (status == SALLY_ACTION_BUFFER_TOO_SMALL && query.ReasonLength > buffer.size())
            {
                buffer.resize(query.ReasonLength);
                continue;
            }
            if ((status != SALLY_ACTION_OK && status != SALLY_ACTION_UNAVAILABLE) || query.ReasonLength > buffer.size())
                return {};
            std::wstring reason;
            reason.assign(buffer.begin(), buffer.begin() + query.ReasonLength);
            if (!ValidReason(reason))
                return {};
            return {status == SALLY_ACTION_OK && (query.Flags & SALLY_ACTION_AVAILABLE) != 0,
                (query.Flags & SALLY_ACTION_CHECKED) != 0, std::move(reason)};
        }
        return {};
    }

    bool Execute(const std::shared_ptr<Endpoint>& endpoint, const Action& action, const Origin& origin)
    {
        auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
        if (!lease || !Validate(endpoint, origin))
            return false;
        CallbackLease callback(*this, endpoint);
        if (!callback) return false;
        const auto captured = Abi(origin, endpoint->Callbacks.CallbackOriginSize);
        try { return endpoint->Callbacks.Execute(endpoint->Callbacks.UserData, action.Adapter, &captured) == SALLY_ACTION_OK; }
        catch (...) { return false; }
    }

    SallyActionStatusV1 Capture(const std::shared_ptr<Endpoint>& endpoint, std::uint32_t source, Origin& origin, bool semanticOnly = false)
    {
        if (GetCurrentThreadId() != endpoint->Target->Thread)
            return SALLY_ACTION_WRONG_THREAD;
        auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
        if (!lease || endpoint->Owner->Status != Phase::Serving || endpoint->Closing || endpoint->Target->Dead)
            return SALLY_ACTION_QUIESCING;
        origin = Dispatcher->CaptureEndpoint(endpoint->Id, GetCurrentThreadId());
        if (!origin.Endpoint || !origin.BindingGeneration)
            return SALLY_ACTION_QUIESCING;
        origin.ProviderConnection = endpoint->Owner->Id;
        origin.ProviderGeneration = endpoint->Owner->Generation;
        origin.FocusWindow = reinterpret_cast<std::uintptr_t>(endpoint->Target->Handle);
        origin.FocusGeneration = endpoint->Target->Cookie;
        origin.Source = static_cast<ActionSource>(source);
        SallyActionStateV1 state;
        if (!CaptureState(endpoint, state) || !Live(endpoint, origin))
            return SALLY_ACTION_STALE_ORIGIN;
        std::copy(std::begin(state.Values), std::end(state.Values), origin.ProviderState.begin());
        const auto generation = Dispatcher->Read();
        if (!semanticOnly && (generation->CatalogueGeneration != origin.CatalogueGeneration || !generation->Bindings || generation->Bindings->Generation != origin.BindingGeneration))
            return SALLY_ACTION_STALE_ORIGIN;
        return SALLY_ACTION_OK;
    }

    SallyActionStatusV1 Decode(const std::shared_ptr<Endpoint>& endpoint, const SallyActionOriginV1* source, Origin& origin)
    {
        if (!OriginHeader(source) || !Header(&source->State) || source->Reserved || source->Source > SALLY_ACTION_SOURCE_PALETTE ||
            !source->CatalogueGeneration || !source->BindingGeneration ||
            (source->Size >= sizeof(SallyActionOriginV1) && (source->Reserved2 || (source->InputModifiers & ~15u))))
            return SALLY_ACTION_INVALID_ARGUMENT;
        if (source->Connection != endpoint->Owner->Id || source->Endpoint != endpoint->Id || source->ConnectionGeneration != endpoint->Owner->Generation)
            return SALLY_ACTION_STALE_ORIGIN;
        // Context is host-owned; the ABI carries an endpoint generation instead
        // of a borrowed string or a pointer into the provider's window object.
        origin = Dispatcher->CaptureEndpoint(endpoint->Id, endpoint->Target->Thread);
        if (!origin.Endpoint || origin.EndpointGeneration != source->EndpointGeneration)
            return SALLY_ACTION_STALE_ORIGIN;
        origin.CatalogueGeneration = source->CatalogueGeneration;
        origin.BindingGeneration = source->BindingGeneration;
        origin.ProviderConnection = source->Connection;
        origin.ProviderGeneration = source->ConnectionGeneration;
        std::copy(std::begin(source->State.Values), std::end(source->State.Values), origin.ProviderState.begin());
        origin.Source = static_cast<ActionSource>(source->Source);
        origin.InputModifiers = source->Size >= sizeof(SallyActionOriginV1) ? static_cast<std::uint16_t>(source->InputModifiers) : 0;
        origin.FocusWindow = reinterpret_cast<std::uintptr_t>(endpoint->Target->Handle);
        origin.FocusGeneration = endpoint->Target->Cookie;
        return SALLY_ACTION_OK;
    }

    void ClosePalette(const std::shared_ptr<Endpoint>& endpoint)
    {
        // Only the owner reads HWNDs. Cross-thread teardown wakes this window
        // with its cookie; the outstanding callback lease prevents early drain.
        if (endpoint->Target->Thread == GetCurrentThreadId() && endpoint->PaletteWindow)
            SendMessageW(endpoint->PaletteWindow, WM_CLOSE, 0, 0);
    }

    bool PaletteValid(const std::shared_ptr<Endpoint>& endpoint, const Origin& origin)
    {
        const auto generation = Dispatcher->Read();
        return generation->Bindings && generation->CatalogueGeneration == origin.CatalogueGeneration &&
            generation->Bindings->Generation == origin.BindingGeneration && Validate(endpoint, origin);
    }

    void Cleanup(const std::shared_ptr<Endpoint>& endpoint)
    {
        if (!endpoint->Closing || endpoint->ActiveCallbacks || !Dispatcher->Quiesce(endpoint->Id, std::chrono::milliseconds(0)) || !Dispatcher->Retire(endpoint->Id))
            return;
        std::lock_guard<std::mutex> lock(Mutex);
        endpoint->Target->Endpoints.erase(endpoint->Id);
        Endpoints.erase(endpoint->Id);
    }

    void Notify(const std::shared_ptr<Window>& window)
    {
        std::vector<std::shared_ptr<Endpoint>> endpoints;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            for (const auto id : window->Endpoints)
            {
                const auto found = Endpoints.find(id);
                if (found != Endpoints.end()) endpoints.push_back(found->second);
            }
        }
        const auto generation = Dispatcher->Read();
        for (const auto& endpoint : endpoints)
        {
            if (endpoint->PaletteActive && !PaletteValid(endpoint, endpoint->PaletteOrigin)) ClosePalette(endpoint);
            if (!generation->Bindings) continue;
            if (endpoint->Closing) { Cleanup(endpoint); continue; }
            if (!endpoint->Callbacks.BindingsChanged || endpoint->Notified == generation->Bindings->Generation || endpoint->Owner->Status != Phase::Serving)
                continue;
            auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
            if (!lease) continue;
            CallbackLease callback(*this, endpoint);
            if (!callback) continue;
            endpoint->Notified = generation->Bindings->Generation;
            try { endpoint->Callbacks.BindingsChanged(endpoint->Callbacks.UserData, endpoint->Notified); }
            catch (...) {}
            Cleanup(endpoint);
        }
    }

    static LRESULT CALLBACK WindowProc(HWND handle, UINT message, WPARAM low, LPARAM high, UINT_PTR, DWORD_PTR reference)
    {
        try { return ForwardWindow(handle, message, low, high, reference); }
        catch (...) { return DefWindowProcW(handle, message, low, high); }
    }

    static LRESULT ForwardWindow(HWND handle, UINT message, WPARAM low, LPARAM high, DWORD_PTR reference)
    {
        auto window = reinterpret_cast<Window*>(reference)->shared_from_this();
        auto service = window->Owner;
        std::vector<std::shared_ptr<Connection>> connections;
        {
            std::lock_guard<std::mutex> lock(service->Mutex);
            for (const auto& pair : window->Connections) connections.push_back(pair.second);
        }
        // Forwarding to the DLL's original window procedure is also executable
        // plugin code. Host-only teardown leases protect its WM_CLOSE/DESTROY
        // stack after ordinary action admission has stopped.
        std::vector<PluginActionLifetime::Lease> leases;
        bool mapped = true;
        for (const auto& connection : connections)
        {
            auto lease = connection->Lifetime->AcquireCurrent(GetCurrentThreadId());
            if (!lease) lease = connection->Lifetime->AcquireConnecting(GetCurrentThreadId());
            if (!lease) lease = connection->Lifetime->AcquireQuiescing(GetCurrentThreadId());
            if (!lease && connection->Lifetime->Read().Status != PluginActionLifetime::Phase::RetainedUntilExit)
                mapped = false;
            leases.push_back(std::move(lease));
        }
        if (message == PluginActionWakeMessage || message == PluginActionBindingsMessage || (PluginActionFocusMessage() && message == PluginActionFocusMessage()))
        {
            if (window->Dead)
                return 0;
            if (Cookie(low, high) != window->Cookie)
                return mapped ? DefSubclassProc(handle, message, low, high) : DefWindowProcW(handle, message, low, high);
            try
            {
                if ((PluginActionFocusMessage() && message == PluginActionFocusMessage()))
                    service->RestoreEditorFocus(window);
                else if (message == PluginActionBindingsMessage)
                    service->Notify(window);
                else
                {
                    std::vector<std::shared_ptr<Endpoint>> endpoints;
                    {
                        std::lock_guard<std::mutex> lock(service->Mutex);
                        for (const auto id : window->Endpoints)
                        {
                            const auto found = service->Endpoints.find(id);
                            if (found != service->Endpoints.end()) endpoints.push_back(found->second);
                        }
                    }
                    for (const auto& endpoint : endpoints)
                    {
                        auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
                        if (lease && endpoint->Owner->Status == Phase::Serving && !endpoint->Closing)
                            for (const auto& request : service->Dispatcher->TakeQueued(endpoint->Id, GetCurrentThreadId()))
                                service->Run(endpoint, request.ActionId, request.Source);
                        service->Cleanup(endpoint);
                    }
                }
            }
            catch (...) {}
            return 0;
        }
        if (message == WM_NCDESTROY)
        {
            window->Dead = true;
            std::vector<std::shared_ptr<Endpoint>> endpoints;
            {
                std::lock_guard<std::mutex> lock(service->Mutex);
                for (const auto id : window->Endpoints)
                {
                    const auto found = service->Endpoints.find(id);
                    if (found != service->Endpoints.end()) endpoints.push_back(found->second);
                }
            }
            for (const auto& endpoint : endpoints)
            {
                endpoint->Closing = true;
                service->ClosePalette(endpoint);
                service->Cleanup(endpoint);
            }
            RemoveWindowSubclass(handle, WindowProc, window->Subclass);
            {
                std::lock_guard<std::mutex> lock(service->Mutex);
                service->Windows.erase(handle);
            }
        }
        return mapped ? DefSubclassProc(handle, message, low, high) : DefWindowProcW(handle, message, low, high);
    }

    SallyActionStatusV1 Run(const std::shared_ptr<Endpoint>& endpoint, const std::wstring& id, const Origin& origin)
    {
        const auto generation = Dispatcher->Read();
        const auto action = generation->Catalogue->Find(id);
        if (action && action->OpensPalette)
        {
            if (!PaletteValid(endpoint, origin)) return SALLY_ACTION_STALE_ORIGIN;
            if (!Dispatcher->Query({id, origin}, GetCurrentThreadId()).Enabled) return SALLY_ACTION_UNAVAILABLE;
            const auto encoded = Abi(origin);
            // The modal service starts outside a dispatcher Execute frame, so
            // its eventual selection may execute on this same endpoint.
            return ShowPalette(endpoint->Owner->Id, endpoint->Id, &encoded);
        }
        return Status(Dispatcher->Submit({id, origin}, GetCurrentThreadId()));
    }

    SallyActionStatusV1 Register(std::uint64_t connectionId, const SallyActionEndpointV1* descriptor, std::uint64_t* token);
    SallyActionStatusV1 Unregister(std::uint64_t connectionId, std::uint64_t token);
    SallyActionStatusV1 Context(std::uint64_t connectionId, std::uint64_t token, SallyActionTextV1 context);
    SallyActionStatusV1 CompletePendingMetadata(const std::shared_ptr<Endpoint>& endpoint, std::uint32_t source);
    SallyActionStatusV1 CaptureOrigin(std::uint64_t connectionId, std::uint64_t token, std::uint32_t source, SallyActionOriginV1* origin);
    SallyActionStatusV1 QueryAction(std::uint64_t connectionId, std::uint64_t token, SallyActionTextV1 action, const SallyActionOriginV1* source, SallyActionQueryV1* query);
    SallyActionStatusV1 InvokeAction(std::uint64_t connectionId, std::uint64_t token, SallyActionTextV1 action, const SallyActionOriginV1* source);
    SallyActionStatusV1 HandleKey(std::uint64_t connectionId, std::uint64_t token, const SallyActionInputV1* input, std::uint32_t* resolution);
    SallyActionStatusV1 GetBindings(std::uint64_t connectionId, SallyActionTextV1 action, SallyActionTextV1 context, SallyActionKeyV1* keys,
        std::uint32_t capacity, std::uint32_t* required, std::uint64_t* generation);
    SallyActionStatusV1 FormatShortcut(std::uint64_t connectionId, SallyActionTextV1 action, SallyActionTextV1 context, std::uint16_t* text,
        std::uint32_t capacity, std::uint32_t* required, std::uint64_t* generation);
    SallyActionStatusV1 ShowPalette(std::uint64_t connectionId, std::uint64_t token, const SallyActionOriginV1* source);
    SallyActionStatusV1 ReplaceDynamic(std::uint64_t connectionId, const SallyActionMetadataV1* const* rows, std::uint32_t count);
    SallyActionStatusV1 CaptureMainMenu(std::uint64_t connection, std::uint64_t* ticket);
    SallyActionStatusV1 InvokeMainMenu(std::uint64_t connection, std::uint64_t ticket, std::uint32_t command);
    SallyActionStatusV1 CaptureMainTarget(std::uint64_t connection, std::uint64_t* ticket);
    SallyActionStatusV1 CaptureMainPanel(std::uint64_t connection, std::uint32_t panel, std::uint64_t* ticket);
    SallyActionStatusV1 CaptureDestination(std::uint64_t, std::uint32_t, SallyActionTextV1, std::uint32_t, SallyActionTextV1, std::uint64_t*);
    SallyActionStatusV1 ReadDestination(std::uint64_t, std::uint64_t, SallyActionDestinationBufferV1*);
    SallyActionStatusV1 CompleteDestination(std::uint64_t, std::uint64_t, std::uint32_t, std::uint32_t, SallyActionTextV1, SallyActionTextV1);
    SallyActionStatusV1 InvokeMainPanel(std::uint64_t connection, std::uint64_t ticket, SallyActionMainPanelCallbackV1 callback, void* userData);
    static SallyActionStatusV1 SALLY_ACTION_CALL ValidatePanelCommand(void*, std::uint32_t) { return SALLY_ACTION_OK; }
    SallyActionStatusV1 InvokeMainPanelCommand(std::uint64_t connection, std::uint64_t ticket, const SallyActionMainPanelCommandV1* command);
    SallyActionStatusV1 PostMainTarget(std::uint64_t connection, std::uint64_t ticket, std::uint32_t command);
    static std::wstring ActionIdentity(const std::shared_ptr<Connection>& owner, const std::wstring& local)
    {
        return owner->Builtin ? local : PluginResourceActionId(owner->Owner, local);
    }
    static std::wstring ContextIdentity(const std::shared_ptr<Connection>& owner, const std::wstring& local)
    {
        return owner->Builtin ? local : PluginResourceContextId(owner->Owner, local);
    }
    static std::pair<std::wstring, std::wstring> BindingIdentity(const std::shared_ptr<Connection>& owner, const std::wstring& local, const std::wstring& context)
    {
        if (!owner->Builtin && owner->Declared)
            for (const auto& row : owner->Declared->Actions)
                if (row.MenuCommand && row.Definition.Id == local)
                    return context == L"main" || context == L"main.panel" ?
                        std::pair<std::wstring, std::wstring>{PluginMenuActionId(owner->Owner, *row.MenuCommand), context == L"main" ? L"core.main" : L"core.main.panel"} :
                        std::pair<std::wstring, std::wstring>{};
        return {ActionIdentity(owner, local), ContextIdentity(owner, context)};
    }
    static const SallyActionHostV1& Table();
    void DeliverMetadata();
    bool QueueEdit(const std::shared_ptr<Endpoint>& endpoint, const Origin& origin, const std::wstring& id);
    void DeliverEdit(std::uint64_t ticket);
    void RestoreEditorFocus(const std::shared_ptr<Window>& window);
};

SallyActionStatusV1 NativePluginActionService::Impl::Register(std::uint64_t connectionId,
    const SallyActionEndpointV1* descriptor, std::uint64_t* token)
{
    if (!token) return SALLY_ACTION_INVALID_ARGUMENT;
    *token = 0;
    const auto prefix = offsetof(SallyActionEndpointV1, CallbackOriginSize);
    if (!descriptor || descriptor->Version != SALLY_ACTIONS_ABI_V1 ||
        (descriptor->Size != prefix && descriptor->Size < sizeof(*descriptor)) ||
        !descriptor->Capture || !descriptor->Query || !descriptor->Execute ||
        !descriptor->Window || descriptor->Window > (std::numeric_limits<std::uintptr_t>::max)())
        return SALLY_ACTION_INVALID_ARGUMENT;
    const auto extent = descriptor->Size >= sizeof(*descriptor) ? descriptor->CallbackOriginSize : 0;
    if ((extent && extent != SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE && extent != sizeof(SallyActionOriginV1)) ||
        (descriptor->Size >= sizeof(*descriptor) && descriptor->Reserved))
        return SALLY_ACTION_INVALID_ARGUMENT;
    auto connection = Find(connectionId);
    if (!connection || (connection->Status != Phase::Connecting && connection->Status != Phase::Serving))
        return SALLY_ACTION_QUIESCING;
    auto lease = connection->Lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!lease) lease = connection->Lifetime->AcquireConnecting(GetCurrentThreadId());
    if (!lease) return SALLY_ACTION_QUIESCING;
    std::wstring localContext;
    if (!IdentityText(descriptor->Context, localContext)) return SALLY_ACTION_INVALID_ARGUMENT;
    if (std::none_of(connection->Declared->Contexts.begin(), connection->Declared->Contexts.end(),
        [&](const PluginActionContext& value) { return value.Id == localContext; }))
        return SALLY_ACTION_MISSING;
    const auto handle = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(descriptor->Window));
    DWORD process = 0;
    const auto thread = GetWindowThreadProcessId(handle, &process);
    if (!thread || process != GetCurrentProcessId()) return SALLY_ACTION_INVALID_ARGUMENT;
    if (thread != GetCurrentThreadId()) return SALLY_ACTION_WRONG_THREAD;
    std::shared_ptr<Window> window;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Windows.find(handle);
        if (found != Windows.end()) window = found->second;
    }
    const bool created = !window;
    if (window && window->Dead) return SALLY_ACTION_UNAVAILABLE;
    if (created)
    {
        window = std::make_shared<Window>();
        window->Owner = shared_from_this();
        window->Handle = handle;
        window->Thread = thread;
        window->Cookie = NextIdentity(NextWindowIdentity);
        window->Subclass = reinterpret_cast<UINT_PTR>(window.get());
        if (!window->Cookie) return SALLY_ACTION_INTERNAL_ERROR;
        // Ownership must be allocated before installing any live forwarding
        // subclass. An allocation failure must never expose an unleased WndProc.
        window->Connections.emplace(connectionId, connection);
        {
            std::lock_guard<std::mutex> lock(Mutex);
            Windows.emplace(handle, window);
        }
        if (!SetWindowSubclass(handle, WindowProc, window->Subclass, reinterpret_cast<DWORD_PTR>(window.get())))
        {
            std::lock_guard<std::mutex> lock(Mutex);
            Windows.erase(handle);
            return SALLY_ACTION_INTERNAL_ERROR;
        }
    }
    // Window records remain until WM_NCDESTROY, even after explicit unregister:
    // the original DLL window procedure still needs mapping protection.
    if (!created)
    {
        std::lock_guard<std::mutex> lock(Mutex);
        window->Connections.emplace(connectionId, connection);
    }
    auto endpoint = std::make_shared<Endpoint>();
    endpoint->Owner = connection;
    endpoint->Target = window;
    std::memcpy(&endpoint->Callbacks, descriptor, (std::min)(static_cast<std::size_t>(descriptor->Size), sizeof(endpoint->Callbacks)));
    endpoint->Callbacks.Size = sizeof(endpoint->Callbacks);
    endpoint->Callbacks.CallbackOriginSize = extent ? extent : SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE;
    endpoint->Callbacks.Context = {}; // no borrowed descriptor pointer survives
    std::weak_ptr<Endpoint> weak = endpoint;
    const auto origin = Dispatcher->Register({thread,
        [service = shared_from_this(), weak](const Origin& source)
        { const auto target = weak.lock(); return target && service->Validate(target, source); },
        [service = shared_from_this(), weak](const Action& action, const Origin& source)
        { const auto target = weak.lock(); return target ? service->Query(target, action, source) : Availability{}; },
        [service = shared_from_this(), weak](const Action& action, const Origin& source)
        { const auto target = weak.lock(); return target && service->Execute(target, action, source); }},
        ContextIdentity(connection, localContext));
    if (!origin.Endpoint) return SALLY_ACTION_MISSING;
    endpoint->Id = origin.Endpoint;
    try
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (connection->Status != Phase::Connecting && connection->Status != Phase::Serving)
            endpoint->Closing = true;
        Endpoints.emplace(endpoint->Id, endpoint);
        try { window->Endpoints.insert(endpoint->Id); }
        catch (...) { Endpoints.erase(endpoint->Id); throw; }
    }
    catch (...)
    {
        Dispatcher->Quiesce(endpoint->Id, std::chrono::milliseconds(0));
        Dispatcher->Retire(endpoint->Id);
        throw;
    }
    if (endpoint->Closing)
    {
        Cleanup(endpoint);
        return SALLY_ACTION_QUIESCING;
    }
    *token = endpoint->Id;
    Wake(handle, PluginActionBindingsMessage, window->Cookie);
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::Unregister(std::uint64_t connectionId, std::uint64_t token)
{
    const auto endpoint = Find(connectionId, token);
    if (!endpoint) return SALLY_ACTION_MISSING;
    if (endpoint->Target->Thread != GetCurrentThreadId()) return SALLY_ACTION_WRONG_THREAD;
    endpoint->Closing = true;
    ClosePalette(endpoint);
    Cleanup(endpoint);
    return Find(connectionId, token) ? SALLY_ACTION_QUEUED : SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::Context(std::uint64_t connectionId, std::uint64_t token, SallyActionTextV1 context)
{
    const auto endpoint = Find(connectionId, token);
    if (!endpoint) return SALLY_ACTION_MISSING;
    if (endpoint->Target->Thread != GetCurrentThreadId()) return SALLY_ACTION_WRONG_THREAD;
    std::wstring local;
    if (!IdentityText(context, local)) return SALLY_ACTION_INVALID_ARGUMENT;
    if (endpoint->Closing || endpoint->Owner->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    if (std::none_of(endpoint->Owner->Declared->Contexts.begin(), endpoint->Owner->Declared->Contexts.end(),
        [&](const PluginActionContext& value) { return value.Id == local; }))
        return SALLY_ACTION_MISSING;
    const auto previous = Dispatcher->CaptureEndpoint(token, GetCurrentThreadId());
    const auto changed = Dispatcher->SetContext(token, GetCurrentThreadId(), ContextIdentity(endpoint->Owner, local));
    if (changed.Endpoint && changed.EndpointGeneration != previous.EndpointGeneration) ClosePalette(endpoint);
    return changed.Endpoint ? SALLY_ACTION_OK : SALLY_ACTION_QUIESCING;
}

SallyActionStatusV1 NativePluginActionService::Impl::CompletePendingMetadata(const std::shared_ptr<Endpoint>& endpoint, std::uint32_t source)
{
    if (GetCurrentThreadId() != endpoint->Target->Thread) return SALLY_ACTION_WRONG_THREAD;
    if (!endpoint->Owner->DynamicPending) return SALLY_ACTION_OK;
    auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
    CallbackLease callback(*this, endpoint);
    if (!lease || !callback) return SALLY_ACTION_QUIESCING;
    Origin before;
    const auto captured = Capture(endpoint, source, before, true);
    if (captured != SALLY_ACTION_OK) return captured;
    if (GetCurrentThreadId() == MainThread) DeliverMetadata();
    else
    {
        DWORD_PTR ignored = 0;
        // No lock or borrowed payload crosses this bounded owner-thread call.
        // Publication cannot turn a timed-out request into later execution.
        if (!SendMessageTimeoutW(Broker.load(), PluginActionMetadataMessage, 0, 0, SMTO_ABORTIFHUNG, 2000, &ignored))
            return SALLY_ACTION_UNAVAILABLE;
    }
    if (endpoint->Owner->DynamicPending || endpoint->Owner->DynamicRejected) return SALLY_ACTION_UNAVAILABLE;
    return Validate(endpoint, before) ? SALLY_ACTION_OK : SALLY_ACTION_STALE_ORIGIN;
}

SallyActionStatusV1 NativePluginActionService::Impl::CaptureOrigin(std::uint64_t connectionId, std::uint64_t token,
    std::uint32_t source, SallyActionOriginV1* result)
{
    if (!OriginHeader(result) || source > SALLY_ACTION_SOURCE_PALETTE) return SALLY_ACTION_INVALID_ARGUMENT;
    const auto capacity = result->Size;
    const auto endpoint = Find(connectionId, token);
    if (!endpoint) return SALLY_ACTION_MISSING;
    // A menu/toolbar capture must own the published generation before entering
    // its message loop, just as the first saved shortcut does. Do not silently
    // lose the first menu choice to this endpoint's queued metadata replacement.
    const auto publication = CompletePendingMetadata(endpoint, source);
    if (publication != SALLY_ACTION_OK) return publication;
    Origin origin;
    const auto status = Capture(endpoint, source, origin);
    if (status == SALLY_ACTION_OK)
    {
        auto encoded = Abi(origin);
        encoded.Size = (std::min)(capacity, static_cast<std::uint32_t>(sizeof(encoded)));
        std::memcpy(result, &encoded, encoded.Size);
    }
    Cleanup(endpoint);
    return status;
}

SallyActionStatusV1 NativePluginActionService::Impl::QueryAction(std::uint64_t connectionId, std::uint64_t token,
    SallyActionTextV1 name, const SallyActionOriginV1* captured, SallyActionQueryV1* query)
{
    if (!Header(query) || query->Reserved || (query->ReasonCapacity && !query->Reason) || query->ReasonCapacity > MaximumTextUnits)
        return SALLY_ACTION_INVALID_ARGUMENT;
    query->Flags = 0;
    query->ReasonLength = 0;
    const auto endpoint = Find(connectionId, token);
    if (!endpoint) return SALLY_ACTION_MISSING;
    if (GetCurrentThreadId() != endpoint->Target->Thread) return SALLY_ACTION_WRONG_THREAD;
    std::wstring local;
    if (!IdentityText(name, local)) return SALLY_ACTION_INVALID_ARGUMENT;
    Origin origin;
    const auto decoded = Decode(endpoint, captured, origin);
    if (decoded != SALLY_ACTION_OK) return decoded;
    auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!lease || endpoint->Owner->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    if (!Validate(endpoint, origin)) return SALLY_ACTION_STALE_ORIGIN;
    const auto id = ActionIdentity(endpoint->Owner, local);
    const auto generation = Dispatcher->Read();
    if (!generation->Catalogue->Find(id)) return SALLY_ACTION_MISSING;
    const auto result = Dispatcher->Query({id, origin}, GetCurrentThreadId());
    const bool valid = Validate(endpoint, origin);
    Cleanup(endpoint);
    const auto current = Dispatcher->Read();
    if (!valid || current->CatalogueGeneration != origin.CatalogueGeneration || !current->Bindings || current->Bindings->Generation != origin.BindingGeneration)
        return SALLY_ACTION_STALE_ORIGIN;
    query->Flags = (result.Enabled ? SALLY_ACTION_AVAILABLE : 0) | (result.Checked ? SALLY_ACTION_CHECKED : 0);
    query->ReasonLength = static_cast<std::uint32_t>(result.Reason.size());
    if (query->ReasonLength > query->ReasonCapacity) return SALLY_ACTION_BUFFER_TOO_SMALL;
    if (query->ReasonLength) std::copy(result.Reason.begin(), result.Reason.end(), query->Reason);
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::InvokeAction(std::uint64_t connectionId, std::uint64_t token,
    SallyActionTextV1 name, const SallyActionOriginV1* captured)
{
    const auto endpoint = Find(connectionId, token);
    if (!endpoint) return SALLY_ACTION_MISSING;
    std::wstring local;
    if (!IdentityText(name, local)) return SALLY_ACTION_INVALID_ARGUMENT;
    Origin origin;
    const auto decoded = Decode(endpoint, captured, origin);
    if (decoded != SALLY_ACTION_OK) return decoded;
    auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!lease || endpoint->Owner->Status != Phase::Serving || endpoint->Closing) return SALLY_ACTION_QUIESCING;
    const auto id = ActionIdentity(endpoint->Owner, local);
    if (GetCurrentThreadId() == endpoint->Target->Thread)
    {
        const auto result = Run(endpoint, id, origin);
        Cleanup(endpoint);
        return result;
    }
    std::uint64_t request = 0;
    const auto result = Dispatcher->Queue({id, origin}, &request);
    if (result == DispatchResult::Queued && !Wake(endpoint->Target->Handle, PluginActionWakeMessage, endpoint->Target->Cookie))
    {
        // An older wake may already have taken the accepted request. Never
        // report a retryable failure for work that can already have executed.
        return Dispatcher->CancelQueued(token, request) ? SALLY_ACTION_UNAVAILABLE : SALLY_ACTION_QUEUED;
    }
    return Status(result);
}

SallyActionStatusV1 NativePluginActionService::Impl::HandleKey(std::uint64_t connectionId, std::uint64_t token,
    const SallyActionInputV1* input, std::uint32_t* disposition)
{
    if (!disposition) return SALLY_ACTION_INVALID_ARGUMENT;
    *disposition = SALLY_ACTION_UNHANDLED;
    if (!Header(input) || (input->Flags & ~15u)) return SALLY_ACTION_INVALID_ARGUMENT;
    if (input->Flags & (SALLY_ACTION_INPUT_PROTECTED | SALLY_ACTION_INPUT_COMPOSITION | SALLY_ACTION_INPUT_ALTGR))
        return SALLY_ACTION_OK;
    const auto endpoint = Find(connectionId, token);
    if (!endpoint) return SALLY_ACTION_MISSING;
    if (endpoint->Target->Thread != GetCurrentThreadId()) return SALLY_ACTION_WRONG_THREAD;
    const Chord chord{input->Key.VirtualKey, input->Key.Modifiers};
    if (!chord.Valid()) return SALLY_ACTION_INVALID_ARGUMENT;
    if (endpoint->Owner->DynamicPending)
    {
        *disposition = SALLY_ACTION_SUPPRESSED;
        const auto publication = CompletePendingMetadata(endpoint, SALLY_ACTION_SOURCE_KEYBOARD);
        if (publication != SALLY_ACTION_OK) return publication;
        *disposition = SALLY_ACTION_UNHANDLED;
    }
    const auto generation = Dispatcher->Read();
    if (!generation->Bindings) { *disposition = SALLY_ACTION_SUPPRESSED; return SALLY_ACTION_QUIESCING; }
    const auto identity = Dispatcher->CaptureEndpoint(token, GetCurrentThreadId());
    // Even a paused connection never falls back to its old bindable defaults.
    const auto context = identity.Endpoint ? identity.Context : ContextIdentity(endpoint->Owner, L"invalid");
    if (!identity.Endpoint) { *disposition = SALLY_ACTION_SUPPRESSED; return SALLY_ACTION_QUIESCING; }
    const auto resolved = generation->Bindings->Resolve(generation->Catalogue->Graph(), context, chord);
    if (resolved.Kind == ResolutionKind::Unhandled) return SALLY_ACTION_OK;
    *disposition = resolved.Kind == ResolutionKind::Suppressed ? SALLY_ACTION_SUPPRESSED : SALLY_ACTION_RESOLVED;
    if (resolved.Kind == ResolutionKind::Suppressed) return SALLY_ACTION_OK;
    Origin origin;
    const auto captured = Capture(endpoint, SALLY_ACTION_SOURCE_KEYBOARD, origin);
    if (captured != SALLY_ACTION_OK) return captured;
    // Resolve/capture must describe the same immutable map, never a new counter
    // paired with the old lookup's action identity.
    origin.CatalogueGeneration = generation->CatalogueGeneration;
    origin.BindingGeneration = generation->Bindings->Generation;
    origin.InputModifiers = chord.Modifiers;
    auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!lease) return SALLY_ACTION_QUIESCING;
    const auto result = Run(endpoint, resolved.ActionId, origin);
    Cleanup(endpoint);
    return result;
}

SallyActionStatusV1 NativePluginActionService::Impl::GetBindings(std::uint64_t connectionId, SallyActionTextV1 name,
    SallyActionTextV1 contextName, SallyActionKeyV1* keys, std::uint32_t capacity, std::uint32_t* required, std::uint64_t* bindingGeneration)
{
    if (!required || !bindingGeneration || (capacity && !keys)) return SALLY_ACTION_INVALID_ARGUMENT;
    *required = 0;
    *bindingGeneration = 0;
    const auto connection = Find(connectionId);
    if (!connection || (connection->Status != Phase::Connecting && connection->Status != Phase::Serving)) return SALLY_ACTION_QUIESCING;
    std::wstring local, localContext;
    if (!IdentityText(name, local) || !IdentityText(contextName, localContext)) return SALLY_ACTION_INVALID_ARGUMENT;
    const auto identity = BindingIdentity(connection, local, localContext);
    const auto& id = identity.first;
    if ((connection->DynamicPending || connection->DynamicRejected) && !connection->StaticActions.count(id)) return SALLY_ACTION_UNAVAILABLE;
    const auto generation = Dispatcher->Read();
    if (!generation->Bindings) return SALLY_ACTION_QUIESCING;
    const auto& context = identity.second;
    const auto action = generation->Catalogue->Find(id);
    if (!action || !generation->Catalogue->Supports(*action, context)) return SALLY_ACTION_MISSING;
    std::vector<SallyActionKeyV1> result;
    std::set<Chord> seen;
    const auto found = generation->Bindings->Effective.find(id);
    if (found != generation->Bindings->Effective.end())
        for (const auto& binding : found->second)
            if (generation->Catalogue->Graph().IsWithin(context, binding.Context) && seen.insert(binding.Key).second)
                result.push_back({binding.Key.Key, binding.Key.Modifiers});
    *required = static_cast<std::uint32_t>(result.size());
    *bindingGeneration = generation->Bindings->Generation;
    if (capacity < result.size()) return SALLY_ACTION_BUFFER_TOO_SMALL;
    if (!result.empty()) std::copy(result.begin(), result.end(), keys);
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::FormatShortcut(std::uint64_t connectionId, SallyActionTextV1 name,
    SallyActionTextV1 context, std::uint16_t* text, std::uint32_t capacity, std::uint32_t* required, std::uint64_t* generation)
{
    if (!required || !generation || (capacity && !text)) return SALLY_ACTION_INVALID_ARGUMENT;
    *required = 0;
    *generation = 0;
    const auto connection = Find(connectionId);
    if (!connection || (connection->Status != Phase::Connecting && connection->Status != Phase::Serving)) return SALLY_ACTION_QUIESCING;
    std::wstring local, localContext;
    if (!IdentityText(name, local) || !IdentityText(context, localContext)) return SALLY_ACTION_INVALID_ARGUMENT;
    const auto identity = BindingIdentity(connection, local, localContext);
    const auto& id = identity.first;
    if ((connection->DynamicPending || connection->DynamicRejected) && !connection->StaticActions.count(id)) return SALLY_ACTION_UNAVAILABLE;
    const auto snapshot = Dispatcher->Read();
    if (!snapshot->Bindings) return SALLY_ACTION_QUIESCING;
    const auto& scoped = identity.second;
    const auto action = snapshot->Catalogue->Find(id);
    if (!action || !snapshot->Catalogue->Supports(*action, scoped)) return SALLY_ACTION_MISSING;
    std::wstring label;
    std::set<Chord> seen;
    const auto found = snapshot->Bindings->Effective.find(id);
    if (found != snapshot->Bindings->Effective.end())
        for (const auto& binding : found->second)
            if (snapshot->Catalogue->Graph().IsWithin(scoped, binding.Context) && seen.insert(binding.Key).second)
            {
                if (!label.empty()) label += L", ";
                label += FormatActionChord(binding.Key);
            }
    *generation = snapshot->Bindings->Generation;
    *required = static_cast<std::uint32_t>(label.size());
    if (capacity < label.size()) return SALLY_ACTION_BUFFER_TOO_SMALL;
    if (!label.empty()) std::copy(label.begin(), label.end(), text);
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::ShowPalette(std::uint64_t connectionId, std::uint64_t token, const SallyActionOriginV1* source)
{
    const auto endpoint = Find(connectionId, token);
    if (!endpoint) return SALLY_ACTION_MISSING;
    if (GetCurrentThreadId() != endpoint->Target->Thread) return SALLY_ACTION_WRONG_THREAD;
    if (endpoint->PaletteActive || GetCapture() || !IsWindowEnabled(endpoint->Target->Handle)) return SALLY_ACTION_UNAVAILABLE;
    Origin origin;
    const auto decoded = Decode(endpoint, source, origin);
    if (decoded != SALLY_ACTION_OK) return decoded;
    auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!lease || !PaletteValid(endpoint, origin)) return SALLY_ACTION_STALE_ORIGIN;
    CallbackLease callback(*this, endpoint);
    if (!callback) return SALLY_ACTION_QUIESCING;
    struct Session
    {
        Impl& Service;
        std::shared_ptr<Endpoint> Target;
        Session(Impl& service, std::shared_ptr<Endpoint> target, const Origin& origin) : Service(service), Target(std::move(target))
        { Target->PaletteActive = true; Target->PaletteOrigin = origin; }
        ~Session()
        {
            Service.ClosePalette(Target);
            Target->PaletteWindow = nullptr;
            Target->PaletteActive = false;
        }
    } session(*this, endpoint, origin);
    PaletteFocusWindow focus(endpoint->Target->Handle);
    origin.Source = ActionSource::Palette;
    origin.InputModifiers = 0;
    const auto snapshot = Dispatcher->Read();
    const auto prefix = endpoint->Owner->Builtin ? endpoint->Owner->Owner + L"." :
        L"plugin.action." + PluginOwnerIdentity(endpoint->Owner->Owner) + L".";
    std::vector<NativePaletteItem> items;
    for (const auto& pair : snapshot->Catalogue->All())
    {
        const auto& row = pair.second;
        if (row.OpensPalette || row.Id.compare(0, prefix.size(), prefix) ||
            !snapshot->Catalogue->Supports(row, origin.Context)) continue;
        const Action* display = &row;
        if (endpoint->Owner->Builtin && row.Label.empty())
            for (const auto& declared : endpoint->Owner->Declared->Actions)
                if (declared.Definition.Id == row.Id) { display = &declared.Definition; break; }
        auto name = DisplayActionText(display->Label);
        if (name.empty()) continue;
        const auto available = Dispatcher->Query({row.Id, origin}, GetCurrentThreadId());
        std::wstring shortcut;
        std::set<Chord> seen;
        const auto bindings = snapshot->Bindings->Effective.find(row.Id);
        if (bindings != snapshot->Bindings->Effective.end())
            for (const auto& binding : bindings->second)
                if (snapshot->Catalogue->Graph().IsWithin(origin.Context, binding.Context) && seen.insert(binding.Key).second)
                {
                    if (!shortcut.empty()) shortcut += L", ";
                    shortcut += FormatActionChord(binding.Key);
                }
        items.push_back({{row.Id, std::move(name), display->Category, row.Aliases, available.Enabled, available.Reason, row.Provider}, std::move(shortcut)});
    }
    if (!PaletteValid(endpoint, origin)) return SALLY_ACTION_STALE_ORIGIN;
    NativePaletteLifetime lifetime;
    lifetime.Opened = [this, endpoint, origin](HWND window)
    {
        if (endpoint->PaletteWindow || !window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return false;
        endpoint->PaletteWindow = window;
        return SetPropW(window, SALLY_ACTION_PALETTE_OWNER_PROPERTY, endpoint->Target->Handle) && PaletteValid(endpoint, origin);
    };
    lifetime.Closed = [endpoint](HWND window) {
        RemovePropW(window, SALLY_ACTION_PALETTE_OWNER_PROPERTY);
        if (endpoint->PaletteWindow == window) endpoint->PaletteWindow = nullptr;
    };
    lifetime.Valid = [this, endpoint, origin] { return PaletteValid(endpoint, origin); };
    const auto liveSource = static_cast<HWND>(GetPropW(endpoint->Target->Handle, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY));
    if (liveSource && GetAncestor(liveSource, GA_ROOT) == endpoint->Target->Handle &&
        GetWindowThreadProcessId(liveSource, nullptr) == GetCurrentThreadId())
        lifetime.Query = [this, endpoint, origin, liveSource](const std::wstring& id) {
            return GetPropW(endpoint->Target->Handle, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY) == liveSource && PaletteValid(endpoint, origin) ?
                Dispatcher->Query({id, origin}, GetCurrentThreadId()) : Availability{};
        };
    std::shared_ptr<const PalettePresenter> presenter;
    { std::lock_guard<std::mutex> lock(Mutex); presenter = Palette; }
    const auto selected = presenter ? (*presenter)(endpoint->Target->Handle, items, endpoint->PaletteRecents, lifetime) :
        ShowActionPalette(endpoint->Target->Handle, items, endpoint->PaletteRecents, lifetime);
    const bool current = PaletteValid(endpoint, origin);
#ifdef _DEBUG
    std::wstring trace = L"Sally endpoint palette: selected=" + selected.Id + L" valid=" + std::to_wstring(current);
    if (!current)
    {
        SallyActionStateV1 state{};
        if (CaptureState(endpoint, state))
            for (std::size_t index = 0; index < origin.ProviderState.size(); ++index)
                trace += L" state" + std::to_wstring(index) + L"=" + std::to_wstring(origin.ProviderState[index]) + L"/" + std::to_wstring(state.Values[index]);
    }
    OutputDebugStringW((trace + L"\n").c_str());
#endif
    if (!current) return SALLY_ACTION_STALE_ORIGIN;
    focus.Restore();
    if (selected.Id.empty()) return SALLY_ACTION_OK;
    if (std::none_of(items.begin(), items.end(), [&](const NativePaletteItem& item) { return item.Search.Id == selected.Id; }))
        return SALLY_ACTION_MISSING;
    if (selected.EditShortcut) return QueueEdit(endpoint, origin, selected.Id) ? SALLY_ACTION_QUEUED : SALLY_ACTION_UNAVAILABLE;
    const auto result = Dispatcher->Submit({selected.Id, origin}, GetCurrentThreadId());
#ifdef _DEBUG
    OutputDebugStringW((L"Sally endpoint palette: dispatch=" + std::to_wstring(static_cast<unsigned>(result)) + L"\n").c_str());
#endif
    if (result == DispatchResult::Executed)
    {
        auto& recents = endpoint->PaletteRecents;
        recents.erase(std::remove(recents.begin(), recents.end(), selected.Id), recents.end());
        recents.insert(recents.begin(), selected.Id);
        if (recents.size() > 12) recents.resize(12);
    }
    return Status(result);
}

bool NativePluginActionService::Impl::QueueEdit(const std::shared_ptr<Endpoint>& endpoint, const Origin& origin, const std::wstring& id)
{
    if (!PaletteValid(endpoint, origin)) return false;
    HWND root = GetAncestor(endpoint->Target->Handle, GA_ROOT);
    DWORD process = 0;
    const auto thread = GetWindowThreadProcessId(root, &process);
    const auto marker = NextIdentity(NextWindowIdentity);
    std::uintptr_t rootMarker = 0;
    if (root && process == GetCurrentProcessId() && thread == endpoint->Target->Thread &&
        marker && marker <= (std::numeric_limits<std::uintptr_t>::max)() &&
        SetPropW(root, EditorReturnRootProperty, reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(marker))))
        rootMarker = static_cast<std::uintptr_t>(marker);
    std::uint64_t ticket;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Publishing || !Editor || !*Editor || Edits.size() >= 64 || !NextEdit) return false;
        ticket = NextEdit++;
        Edits.emplace(ticket, PendingEdit{endpoint, origin, id, root, rootMarker});
    }
    // Transfer the explicit viewer click to the main UI owner before its broker
    // opens a modal. A background main thread cannot reliably activate a dialog
    // while the viewer still owns foreground input. Respect a switch to another app.
    const auto foreground = GetForegroundWindow();
    DWORD foregroundProcess = 0;
    GetWindowThreadProcessId(foreground, &foregroundProcess);
    if (foregroundProcess == GetCurrentProcessId() && IsWindowEnabled(Main)) SetForegroundWindow(Main);
    if (Wake(Broker, PluginActionEditMessage, ticket)) return true;
    std::lock_guard<std::mutex> lock(Mutex);
    Edits.erase(ticket);
    return false;
}

void NativePluginActionService::Impl::DeliverEdit(std::uint64_t ticket)
{
    if (GetCurrentThreadId() != MainThread) return;
    PendingEdit request;
    std::shared_ptr<const ShortcutEditor> editor;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = Edits.find(ticket);
        if (!Publishing || found == Edits.end()) return;
        request = std::move(found->second);
        Edits.erase(found);
        editor = Editor;
    }
    const auto& endpoint = request.Target;
    const auto current = Dispatcher->CaptureEndpoint(endpoint->Id, endpoint->Target->Thread);
    const auto generation = Dispatcher->Read();
    // Editing an action's binding is main-owned configuration, never a viewer
    // operation. Revalidate its host-owned identity without calling the DLL from
    // the main thread. Viewer data is queried/executed only on its owner thread.
    if (!editor || !*editor || endpoint->Closing || endpoint->Target->Dead || endpoint->Owner->Status != Phase::Serving ||
        endpoint->Owner->Generation != request.Source.ProviderGeneration || current.Endpoint != request.Source.Endpoint ||
        current.EndpointGeneration != request.Source.EndpointGeneration || current.Context != request.Source.Context ||
        !generation->Bindings || generation->CatalogueGeneration != request.Source.CatalogueGeneration ||
        generation->Bindings->Generation != request.Source.BindingGeneration || !generation->Catalogue->Find(request.ActionId)) return;
    HWND editorOwner = Main;
    if (endpoint->Target->Thread == MainThread && request.RootMarker && request.ReturnRoot &&
        GetAncestor(endpoint->Target->Handle, GA_ROOT) == request.ReturnRoot &&
        GetAncestor(request.ReturnRoot, GA_ROOTOWNER) == Main &&
        GetWindowThreadProcessId(request.ReturnRoot, nullptr) == MainThread &&
        GetPropW(request.ReturnRoot, EditorReturnRootProperty) == reinterpret_cast<HANDLE>(request.RootMarker) &&
        IsWindowEnabled(request.ReturnRoot)) editorOwner = request.ReturnRoot;
    if (!(*editor)(editorOwner, request.ActionId)) return;
    // Main owns Keyboard, but the originating viewer/dialog owns its input
    // queue. Post a host-owned return request; never activate a borrowed HWND
    // from this foreign UI thread or require the old binding generation.
    const auto window = endpoint->Target;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Publishing || endpoint->Closing || window->Dead || endpoint->Owner->Status != Phase::Serving) return;
        window->Activation = PendingActivation{request.Source, ticket, request.ReturnRoot, request.RootMarker};
    }
    if (!request.RootMarker || !PluginActionFocusMessage() || !Wake(window->Handle, PluginActionFocusMessage(), window->Cookie))
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (window->Activation && window->Activation->Ticket == ticket) window->Activation.reset();
    }
}

void NativePluginActionService::Impl::RestoreEditorFocus(const std::shared_ptr<Window>& window)
{
    if (GetCurrentThreadId() != window->Thread) return;
    std::optional<PendingActivation> request;
    std::shared_ptr<Endpoint> endpoint;
    std::shared_ptr<const EditorActivation> presentation;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        request = std::move(window->Activation);
        window->Activation.reset();
        if (!Publishing || !request) return;
        const auto found = Endpoints.find(request->Source.Endpoint);
        if (found == Endpoints.end()) return;
        endpoint = found->second;
        presentation = ActivationPresenter;
    }
    const auto foreground = presentation && presentation->Foreground ? presentation->Foreground() : GetForegroundWindow();
    // A switch to another application, Sally window, or newer main dialog is
    // newer input intent. Do not steal its foreground on a delayed return.
    if (foreground != Main) return;
    auto lease = endpoint->Owner->Lifetime->AcquireCurrent(GetCurrentThreadId());
    const auto current = Dispatcher->CaptureEndpoint(endpoint->Id, GetCurrentThreadId());
    const auto root = GetAncestor(window->Handle, GA_ROOT);
    DWORD process = 0;
    const auto thread = GetWindowThreadProcessId(root, &process);
    if (!lease || window->Dead || endpoint->Target != window || endpoint->Closing || endpoint->Owner->Status != Phase::Serving ||
        current.Endpoint != request->Source.Endpoint || current.EndpointGeneration != request->Source.EndpointGeneration ||
        current.Context != request->Source.Context || !IsWindowEnabled(window->Handle) || !root || root != request->Root ||
        process != GetCurrentProcessId() || thread != window->Thread || !IsWindowEnabled(root) || !request->RootMarker ||
        GetPropW(root, EditorReturnRootProperty) != reinterpret_cast<HANDLE>(request->RootMarker)) return;
    RemovePropW(root, EditorReturnRootProperty);
    // The owner UI thread retains its current child focus while the main UI
    // thread edits settings. Activate its original live root; never a saved or
    // reused child handle. No plugin callback is needed here.
    if (presentation && presentation->Activate) presentation->Activate(root);
    else SetForegroundWindow(root);
}

SallyActionStatusV1 NativePluginActionService::Impl::ReplaceDynamic(std::uint64_t connectionId,
    const SallyActionMetadataV1* const* rows, std::uint32_t count)
{
    const auto connection = Find(connectionId);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    if (connection->Builtin) return SALLY_ACTION_UNSUPPORTED;
    auto lease = connection->Lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!lease) return SALLY_ACTION_QUIESCING;
    PluginActionMetadata metadata;
    const auto copied = CopyPluginDynamicActions(rows, count, *connection->Declared, metadata);
    if (copied != SALLY_ACTION_OK) return copied;
    if (ResolvePluginActionResourceText(connection->Module, Language, metadata, connection->Declared->Actions.size()) != PluginResourceStatus::Loaded)
        return SALLY_ACTION_INVALID_ARGUMENT;
    std::uint64_t pendingGeneration = 0;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Publishing || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
        auto& pending = Pending[connectionId]; // allocate before revoking the old epoch
        if (!Advance(connection)) { Pending.erase(connectionId); return SALLY_ACTION_QUIESCING; }
        connection->DynamicPending = true;
        pending = {connection, connection->Generation.load(), std::move(metadata)};
        pendingGeneration = pending.Generation;
    }
    if (!Post(Broker, PluginActionMetadataMessage, 0, 0))
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (connection->Generation != pendingGeneration)
            return connection->Status == Phase::Serving ? SALLY_ACTION_QUEUED : SALLY_ACTION_QUIESCING;
        const auto pending = Pending.find(connectionId);
        if (pending == Pending.end())
            return connection->DynamicPending ? SALLY_ACTION_QUEUED :
                connection->DynamicRejected ? SALLY_ACTION_UNAVAILABLE : SALLY_ACTION_OK;
        if (pending->second.Generation != pendingGeneration) return SALLY_ACTION_QUEUED;
        Pending.erase(pending);
        connection->DynamicPending = false;
        connection->DynamicRejected = true;
        return SALLY_ACTION_UNAVAILABLE;
    }
    return SALLY_ACTION_QUEUED;
}

SallyActionStatusV1 NativePluginActionService::Impl::CaptureMainMenu(std::uint64_t id, std::uint64_t* ticket)
{
    if (!ticket) return SALLY_ACTION_INVALID_ARGUMENT;
    *ticket = 0;
    if (GetCurrentThreadId() != MainThread) return SALLY_ACTION_WRONG_THREAD;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    auto lease = connection->Lifetime->AcquireCurrent(MainThread);
    if (!lease) return SALLY_ACTION_QUIESCING;
    std::shared_ptr<const MainMenuTransport> transport;
    const auto generation = connection->Generation.load();
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (Publishing) transport = MainMenus;
    }
    if (!transport || !transport->Capture || !transport->Invoke) return SALLY_ACTION_UNSUPPORTED;
    const auto origin = transport->Capture(); // no plugin/host callback under locks
    if (!origin) return SALLY_ACTION_UNAVAILABLE;
    const auto now = GetTickCount64();
    std::lock_guard<std::mutex> lock(Mutex);
    if (!Publishing || connection->Status != Phase::Serving || connection->Generation != generation || MainMenus != transport)
        return SALLY_ACTION_STALE_ORIGIN;
    for (auto it = MainMenuRequests.begin(); it != MainMenuRequests.end();)
        if (it->second.Expires <= now) it = MainMenuRequests.erase(it); else ++it;
    if (!NextMainMenu || NextMainMenu == UINT64_MAX || MainMenuRequests.size() >= 64) return SALLY_ACTION_UNAVAILABLE;
    const auto value = NextMainMenu++;
    MainMenuRequests.emplace(value, PendingMainMenu{id, generation, now + 600000, *origin});
    *ticket = value;
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::InvokeMainMenu(std::uint64_t id, std::uint64_t ticket, std::uint32_t command)
{
    if (GetCurrentThreadId() != MainThread) return SALLY_ACTION_WRONG_THREAD;
    if (!ticket || command > INT_MAX) return SALLY_ACTION_INVALID_ARGUMENT;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    PendingMainMenu request;
    std::shared_ptr<const MainMenuTransport> transport;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = MainMenuRequests.find(ticket);
        if (found == MainMenuRequests.end() || found->second.Connection != id) return SALLY_ACTION_STALE_ORIGIN;
        request = std::move(found->second);
        MainMenuRequests.erase(found);
        if (Publishing) transport = MainMenus;
    }
    if (!command) return SALLY_ACTION_OK;
    if (request.Panel || !transport || !transport->Invoke || request.Expires <= GetTickCount64() || request.Generation != connection->Generation)
        return SALLY_ACTION_STALE_ORIGIN;
    auto lease = connection->Lifetime->AcquireCurrent(MainThread);
    if (!lease || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    return Status(transport->Invoke(PluginMenuActionId(connection->Owner, static_cast<int>(command)), request.Capture));
}

SallyActionStatusV1 NativePluginActionService::Impl::CaptureMainTarget(std::uint64_t id, std::uint64_t* ticket)
{
    if (!ticket) return SALLY_ACTION_INVALID_ARGUMENT;
    *ticket = 0;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    const auto identity = connection->Lifetime->Read();
    auto lease = connection->Lifetime->Acquire(GetCurrentThreadId(), identity.Connection, identity.Generation);
    if (!lease) return SALLY_ACTION_QUIESCING;
    std::shared_ptr<const MainMenuTransport> transport;
    const auto generation = connection->Generation.load();
    { std::lock_guard<std::mutex> lock(Mutex); if (Publishing) transport = MainMenus; }
    if (!connection->PostTarget || !transport || !transport->CaptureTarget) return SALLY_ACTION_UNSUPPORTED;
    const auto source = transport->CaptureTarget();
    if (!source) return SALLY_ACTION_UNAVAILABLE;
    const auto now = GetTickCount64();
    std::lock_guard<std::mutex> lock(Mutex);
    if (!Publishing || connection->Status != Phase::Serving || connection->Generation != generation || MainMenus != transport)
        return SALLY_ACTION_STALE_ORIGIN;
    for (auto row = MainTargetRequests.begin(); row != MainTargetRequests.end();)
        if (row->second.Expires <= now) row = MainTargetRequests.erase(row); else ++row;
    if (!NextMainMenu || NextMainMenu == UINT64_MAX || MainTargetRequests.size() >= 64) return SALLY_ACTION_UNAVAILABLE;
    const auto value = NextMainMenu++;
    MainTargetRequests.emplace(value, PendingMainTarget{id, generation, now + 600000, identity.Connection, identity.Generation, source});
    *ticket = value;
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::PostMainTarget(std::uint64_t id, std::uint64_t ticket, std::uint32_t command)
{
    if (!ticket || (command > 999999 && command != UINT32_MAX)) return SALLY_ACTION_INVALID_ARGUMENT;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    PendingMainTarget request;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = MainTargetRequests.find(ticket);
        if (found == MainTargetRequests.end() || found->second.Connection != id) return SALLY_ACTION_STALE_ORIGIN;
        request = std::move(found->second); MainTargetRequests.erase(found);
    }
    if (command == UINT32_MAX) return SALLY_ACTION_OK;
    if (request.Generation != connection->Generation || request.Expires <= GetTickCount64()) return SALLY_ACTION_STALE_ORIGIN;
    auto lease = connection->Lifetime->Acquire(GetCurrentThreadId(), request.LifetimeConnection, request.LifetimeGeneration);
    if (!lease) return SALLY_ACTION_QUIESCING;
    return connection->PostTarget && connection->PostTarget(static_cast<int>(command), std::move(request.Source), request.LifetimeConnection, request.LifetimeGeneration) ?
        SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
}

SallyActionStatusV1 NativePluginActionService::Impl::CaptureDestination(std::uint64_t id, std::uint32_t panel,
    SallyActionTextV1 encodedFamily, std::uint32_t supported, SallyActionTextV1 encodedFsName, std::uint64_t* ticket)
{
    if (ticket) *ticket = 0;
    std::wstring family, fsName;
    if (encodedFsName.Reserved || encodedFsName.Length > 128 || (encodedFsName.Length && !IdentityText(encodedFsName, fsName))) return SALLY_ACTION_INVALID_ARGUMENT;
    if (!ticket || panel < 1 || panel > 4 || !supported || (supported & ~7u) || encodedFamily.Length > 128 || !IdentityText(encodedFamily, family))
        return SALLY_ACTION_INVALID_ARGUMENT;
    if (GetCurrentThreadId() != MainThread) return SALLY_ACTION_WRONG_THREAD;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    auto lease = connection->Lifetime->AcquireCurrent(MainThread);
    if (!lease) return SALLY_ACTION_QUIESCING;
    std::shared_ptr<const MainMenuTransport> transport;
    { std::lock_guard<std::mutex> lock(Mutex); if (Publishing) transport = MainMenus; }
    if (!transport || !transport->CaptureDestination) return SALLY_ACTION_UNSUPPORTED;
    auto captured = transport->CaptureDestination(panel, family, supported, fsName);
    if (!captured) return SALLY_ACTION_UNAVAILABLE;
    std::lock_guard<std::mutex> lock(Mutex);
    if (!Publishing || connection->Status != Phase::Serving || transport != MainMenus) return SALLY_ACTION_QUIESCING;
    if (!NextDestination || NextDestination == UINT64_MAX || DestinationRequests.size() >= 64) return SALLY_ACTION_UNAVAILABLE;
    const auto value = NextDestination++;
    DestinationRequests.emplace(value, PendingDestination{id, std::move(*captured)});
    *ticket = value;
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::ReadDestination(std::uint64_t id, std::uint64_t ticket,
    SallyActionDestinationBufferV1* output)
{
    if (!Header(output) || output->Reserved || (output->PrimaryCapacity && !output->Primary) || (output->SecondaryCapacity && !output->Secondary))
        return SALLY_ACTION_INVALID_ARGUMENT;
    output->PrimaryRequired = output->SecondaryRequired = 0; output->Kind = UINT32_MAX;
    if (GetCurrentThreadId() != MainThread) return SALLY_ACTION_WRONG_THREAD;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    std::lock_guard<std::mutex> lock(Mutex);
    const auto found = DestinationRequests.find(ticket);
    if (!Publishing || found == DestinationRequests.end() || found->second.Connection != id) return SALLY_ACTION_STALE_ORIGIN;
    const auto& location = found->second.Value.Suggested;
    if (!location) return SALLY_ACTION_UNAVAILABLE;
    output->Kind = static_cast<std::uint32_t>(location->Kind);
    if (location->Primary.size() >= UINT32_MAX || location->Secondary.size() >= UINT32_MAX) return SALLY_ACTION_UNAVAILABLE;
    output->PrimaryRequired = static_cast<std::uint32_t>(location->Primary.size() + 1);
    output->SecondaryRequired = static_cast<std::uint32_t>(location->Secondary.size() + 1);
    if (output->PrimaryCapacity < output->PrimaryRequired || output->SecondaryCapacity < output->SecondaryRequired) return SALLY_ACTION_BUFFER_TOO_SMALL;
    if (!location->Primary.empty()) std::copy(location->Primary.begin(), location->Primary.end(), output->Primary);
    if (!location->Secondary.empty()) std::copy(location->Secondary.begin(), location->Secondary.end(), output->Secondary);
    output->Primary[location->Primary.size()] = 0;
    output->Secondary[location->Secondary.size()] = 0;
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::CompleteDestination(std::uint64_t id, std::uint64_t ticket,
    std::uint32_t success, std::uint32_t kind, SallyActionTextV1 primary, SallyActionTextV1 secondary)
{
    if (success > 1 || (success && (kind > 2 || primary.Reserved || secondary.Reserved || !primary.Data || !primary.Length ||
        primary.Length > MaximumTextUnits || secondary.Length > MaximumTextUnits || (secondary.Length && !secondary.Data)))) return SALLY_ACTION_INVALID_ARGUMENT;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    auto lease = connection->Lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!lease) return SALLY_ACTION_QUIESCING;
    sally::tabs::PanelLocation actual;
    if (success)
    {
        actual.Kind = static_cast<sally::tabs::LocationKind>(kind);
        actual.Primary.assign(reinterpret_cast<const wchar_t*>(primary.Data), primary.Length);
        if (secondary.Length) actual.Secondary.assign(reinterpret_cast<const wchar_t*>(secondary.Data), secondary.Length);
        if (actual.Primary.find(wchar_t(0)) != std::wstring::npos || actual.Secondary.find(wchar_t(0)) != std::wstring::npos ||
            (kind == 0 && !sally::tabs::IsAbsoluteDestinationFolder(actual.Primary))) return SALLY_ACTION_INVALID_ARGUMENT;
    }
    sally::tabs::OperationDestination captured;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = DestinationRequests.find(ticket);
        if (!Publishing || found == DestinationRequests.end() || found->second.Connection != id) return SALLY_ACTION_STALE_ORIGIN;
        captured = std::move(found->second.Value); DestinationRequests.erase(found);
    }
    if (captured.Complete) captured.Complete(actual, success != 0);
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::CaptureMainPanel(std::uint64_t id, std::uint32_t panel, std::uint64_t* ticket)
{
    if (!ticket || panel < SALLY_ACTION_MAIN_PANEL_SOURCE || panel > SALLY_ACTION_MAIN_PANEL_RIGHT) return SALLY_ACTION_INVALID_ARGUMENT;
    *ticket = 0;
    if (GetCurrentThreadId() != MainThread) return SALLY_ACTION_WRONG_THREAD;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    auto lease = connection->Lifetime->AcquireCurrent(MainThread);
    if (!lease) return SALLY_ACTION_QUIESCING;
    std::shared_ptr<const MainMenuTransport> transport;
    const auto generation = connection->Generation.load();
    { std::lock_guard<std::mutex> lock(Mutex); if (Publishing) transport = MainMenus; }
    if (!transport || !transport->CapturePanel || !transport->InvokePanel) return SALLY_ACTION_UNSUPPORTED;
    const auto captured = transport->CapturePanel(panel, connection->Owner);
    if (!captured) return SALLY_ACTION_UNAVAILABLE;
    const auto now = GetTickCount64();
    std::lock_guard<std::mutex> lock(Mutex);
    if (!Publishing || connection->Status != Phase::Serving || connection->Generation != generation || MainMenus != transport)
        return SALLY_ACTION_STALE_ORIGIN;
    for (auto row = MainMenuRequests.begin(); row != MainMenuRequests.end();)
        if (row->second.Expires <= now) row = MainMenuRequests.erase(row); else ++row;
    if (!NextMainMenu || NextMainMenu == UINT64_MAX || MainMenuRequests.size() >= 64) return SALLY_ACTION_UNAVAILABLE;
    const auto value = NextMainMenu++;
    MainMenuRequests.emplace(value, PendingMainMenu{id, generation, now + 600000, {}, *captured});
    *ticket = value;
    return SALLY_ACTION_OK;
}

SallyActionStatusV1 NativePluginActionService::Impl::InvokeMainPanel(std::uint64_t id, std::uint64_t ticket, SallyActionMainPanelCallbackV1 callback, void* userData)
{
    if (!ticket || (!callback && userData)) return SALLY_ACTION_INVALID_ARGUMENT;
    if (callback && GetCurrentThreadId() != MainThread) return SALLY_ACTION_WRONG_THREAD;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    PendingMainMenu request;
    std::shared_ptr<const MainMenuTransport> transport;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = MainMenuRequests.find(ticket);
        if (found == MainMenuRequests.end() || found->second.Connection != id) return SALLY_ACTION_STALE_ORIGIN;
        request = std::move(found->second); MainMenuRequests.erase(found);
        if (Publishing) transport = MainMenus;
    }
    if (!callback) return SALLY_ACTION_OK;
    if (!request.Panel || !transport || !transport->InvokePanel || request.Expires <= GetTickCount64() || request.Generation != connection->Generation)
        return SALLY_ACTION_STALE_ORIGIN;
    auto lease = connection->Lifetime->AcquireCurrent(MainThread);
    if (!lease || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    return transport->InvokePanel(*request.Panel, callback, userData); // no service lock crosses plugin code
}

SallyActionStatusV1 NativePluginActionService::Impl::InvokeMainPanelCommand(std::uint64_t id, std::uint64_t ticket, const SallyActionMainPanelCommandV1* descriptor)
{
    if (!ticket || !descriptor || descriptor->Size < sizeof(*descriptor) || descriptor->Version != SALLY_ACTIONS_ABI_V1 ||
        (descriptor->Flags & ~SALLY_ACTION_PANEL_COMMAND_MENU_SELECTION) || descriptor->MenuCommand > INT_MAX || !descriptor->Query || !descriptor->Execute)
        return SALLY_ACTION_INVALID_ARGUMENT;
    if (GetCurrentThreadId() != MainThread) return SALLY_ACTION_WRONG_THREAD;
    const auto connection = Find(id);
    if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    if (connection->Builtin) return SALLY_ACTION_UNSUPPORTED;
    PendingMainMenu request;
    std::shared_ptr<const MainMenuTransport> transport;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        const auto found = MainMenuRequests.find(ticket);
        if (found == MainMenuRequests.end() || found->second.Connection != id) return SALLY_ACTION_STALE_ORIGIN;
        request = std::move(found->second); MainMenuRequests.erase(found);
        if (Publishing) transport = MainMenus;
    }
    if (!request.Panel || !transport || !transport->InvokePanel || request.Expires <= GetTickCount64() || request.Generation != connection->Generation)
        return SALLY_ACTION_STALE_ORIGIN;
    auto providerLease = connection->Lifetime->AcquireCurrent(MainThread);
    if (!providerLease || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
    const auto command = *descriptor; // caller storage is not read again after callbacks start
    request.Panel->AllowNativeMenuSelection = (command.Flags & SALLY_ACTION_PANEL_COMMAND_MENU_SELECTION) != 0;
    const auto actionId = PluginMenuActionId(connection->Owner, static_cast<int>(command.MenuCommand));
    // This synchronous adapter is for immutable declarative menu identities.
    // Dynamic script/menu IDs retain their generation-aware menu transport.
    if (!connection->StaticActions.count(actionId)) return SALLY_ACTION_MISSING;
    const auto published = Dispatcher->Read();
    const auto action = published->Catalogue->Find(actionId);
    if (!action || !published->Catalogue->Supports(*action, L"core.main.panel")) return SALLY_ACTION_MISSING;
    struct ActivePanelCommand
    {
        Connection& Owner;
        explicit ActivePanelCommand(Connection& owner) : Owner(owner) { ++Owner.ActivePanelCommands; }
        ~ActivePanelCommand() { --Owner.ActivePanelCommands; }
    } active(*connection);
    const auto validate = [this, connection, transport, request](const Origin&) {
        if (connection->Status != Phase::Serving || connection->Generation != request.Generation || request.Expires <= GetTickCount64()) return false;
        { std::lock_guard<std::mutex> lock(Mutex); if (!Publishing || MainMenus != transport) return false; }
        return transport->InvokePanel(*request.Panel, ValidatePanelCommand, nullptr) == SALLY_ACTION_OK;
    };
    if (!validate({})) return SALLY_ACTION_STALE_ORIGIN;
    // Synchronous endpoint: callbacks cannot be queued, published or retained
    // beyond this call. The surrounding provider lease covers reentrant unload.
    const auto target = Dispatcher->Register({MainThread, validate,
        [command, actionId, panel = request.Panel->Panel](const Action& row, const Origin&) -> Availability {
            if (row.Id != actionId) return {};
            try { return {command.Query(command.UserData, panel) == SALLY_ACTION_OK, false, {}}; }
            catch (...) { return {}; }
        },
        [command, actionId, panel = request.Panel->Panel](const Action& row, const Origin&) {
            if (row.Id != actionId) return false;
            try { return command.Execute(command.UserData, panel) == SALLY_ACTION_OK; }
            catch (...) { return false; }
        }}, L"core.main.panel");
    if (!target.Endpoint) return SALLY_ACTION_UNAVAILABLE;
    struct RetireEndpoint
    {
        std::shared_ptr<ActionDispatcher> Dispatcher;
        std::uint64_t Endpoint;
        ~RetireEndpoint() { Dispatcher->Quiesce(Endpoint, std::chrono::milliseconds(0)); Dispatcher->Retire(Endpoint); }
    } retire{Dispatcher, target.Endpoint};
    auto origin = target;
    origin.Panel = request.Panel->Identity.Panel; origin.Tab = request.Panel->Identity.Tab;
    origin.StateGeneration = request.Panel->Identity.StateGeneration; origin.Source = ActionSource::Menu;
    struct DispatchPanelCommand
    {
        ActionDispatcher& Dispatcher;
        const std::wstring& ActionId;
        Origin Source;
        std::uint32_t Thread;
        static SallyActionStatusV1 SALLY_ACTION_CALL Run(void* data, std::uint32_t) noexcept
        {
            try
            {
                auto& request = *static_cast<DispatchPanelCommand*>(data);
                return Status(request.Dispatcher.Submit({request.ActionId, request.Source}, request.Thread));
            }
            catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
        }
    } delivery{*Dispatcher, actionId, origin, MainThread};
    // Retain the native main owner through the complete pumping execution, not
    // just the validation calls made by the synchronous dispatcher endpoint.
    return transport->InvokePanel(*request.Panel, DispatchPanelCommand::Run, &delivery);
}

const SallyActionHostV1& NativePluginActionService::Impl::Table()
{
    struct Api
    {
        static SallyActionStatusV1 SALLY_ACTION_CALL Register(std::uint64_t c, const SallyActionEndpointV1* d, std::uint64_t* e)
        { if (e) *e = 0; return Route(c, [&](Impl& s) { return s.Register(c, d, e); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Unregister(std::uint64_t c, std::uint64_t e)
        { return Route(c, [&](Impl& s) { return s.Unregister(c, e); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Context(std::uint64_t c, std::uint64_t e, SallyActionTextV1 t)
        { return Route(c, [&](Impl& s) { return s.Context(c, e, t); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Capture(std::uint64_t c, std::uint64_t e, std::uint32_t f, SallyActionOriginV1* o)
        { return Route(c, [&](Impl& s) { return s.CaptureOrigin(c, e, f, o); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Query(std::uint64_t c, std::uint64_t e, SallyActionTextV1 a, const SallyActionOriginV1* o, SallyActionQueryV1* q)
        { return Route(c, [&](Impl& s) { return s.QueryAction(c, e, a, o, q); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Invoke(std::uint64_t c, std::uint64_t e, SallyActionTextV1 a, const SallyActionOriginV1* o)
        { return Route(c, [&](Impl& s) { return s.InvokeAction(c, e, a, o); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Key(std::uint64_t c, std::uint64_t e, const SallyActionInputV1* i, std::uint32_t* r)
        { if (r) *r = SALLY_ACTION_SUPPRESSED; return Route(c, [&](Impl& s) { return s.HandleKey(c, e, i, r); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Bindings(std::uint64_t c, SallyActionTextV1 a, SallyActionTextV1 t, SallyActionKeyV1* k, std::uint32_t n, std::uint32_t* r, std::uint64_t* g)
        { if (r) *r = 0; if (g) *g = 0; return Route(c, [&](Impl& s) { return s.GetBindings(c, a, t, k, n, r, g); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Shortcut(std::uint64_t c, SallyActionTextV1 a, SallyActionTextV1 t, std::uint16_t* k, std::uint32_t n, std::uint32_t* r, std::uint64_t* g)
        { if (r) *r = 0; if (g) *g = 0; return Route(c, [&](Impl& s) { return s.FormatShortcut(c, a, t, k, n, r, g); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Palette(std::uint64_t c, std::uint64_t e, const SallyActionOriginV1* o)
        { return Route(c, [&](Impl& s) { return s.ShowPalette(c, e, o); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Dynamic(std::uint64_t c, const SallyActionMetadataV1* const* r, std::uint32_t n)
        { return Route(c, [&](Impl& s) { return s.ReplaceDynamic(c, r, n); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL CaptureMain(std::uint64_t c, std::uint64_t* t)
        { if (t) *t = 0; return Route(c, [&](Impl& s) { return s.CaptureMainMenu(c, t); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL InvokeMain(std::uint64_t c, std::uint64_t t, std::uint32_t command)
        { return Route(c, [&](Impl& s) { return s.InvokeMainMenu(c, t, command); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL CaptureTarget(std::uint64_t c, std::uint64_t* t)
        { if (t) *t = 0; return Route(c, [&](Impl& s) { return s.CaptureMainTarget(c, t); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL PostTarget(std::uint64_t c, std::uint64_t t, std::uint32_t command)
        { return Route(c, [&](Impl& s) { return s.PostMainTarget(c, t, command); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL CapturePanel(std::uint64_t c, std::uint32_t p, std::uint64_t* t)
        { if (t) *t = 0; return Route(c, [&](Impl& s) { return s.CaptureMainPanel(c, p, t); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL InvokePanel(std::uint64_t c, std::uint64_t t, SallyActionMainPanelCallbackV1 f, void* data)
        { return Route(c, [&](Impl& s) { return s.InvokeMainPanel(c, t, f, data); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL Omission(std::uint64_t c)
        {
            return Route(c, [&](Impl& s) {
                if (GetCurrentThreadId() != s.MainThread) return SALLY_ACTION_WRONG_THREAD;
                const auto connection = s.Find(c);
                if (!connection || connection->Status != Phase::Serving) return SALLY_ACTION_QUIESCING;
                auto lease = connection->Lifetime->AcquireCurrent(s.MainThread);
                if (!lease) return SALLY_ACTION_QUIESCING;
                return sally::operations::OutcomeScope::Omitted() ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
            });
        }
        static SallyActionStatusV1 SALLY_ACTION_CALL DestinationCapture(std::uint64_t c, std::uint32_t p, SallyActionTextV1 f, std::uint32_t k, SallyActionTextV1 fs, std::uint64_t* t)
        { if (t) *t = 0; return Route(c, [&](Impl& s) { return s.CaptureDestination(c, p, f, k, fs, t); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL DestinationRead(std::uint64_t c, std::uint64_t t, SallyActionDestinationBufferV1* b)
        { return Route(c, [&](Impl& s) { return s.ReadDestination(c, t, b); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL DestinationComplete(std::uint64_t c, std::uint64_t t, std::uint32_t ok, std::uint32_t k, SallyActionTextV1 p, SallyActionTextV1 q)
        { return Route(c, [&](Impl& s) { return s.CompleteDestination(c, t, ok, k, p, q); }); }
        static SallyActionStatusV1 SALLY_ACTION_CALL PanelCommand(std::uint64_t c, std::uint64_t t, const SallyActionMainPanelCommandV1* command)
        { return Route(c, [&](Impl& s) { return s.InvokeMainPanelCommand(c, t, command); }); }
    };
        // API thunks are defined with the existing routing guards below.
    static const SallyActionHostV1 table{sizeof(SallyActionHostV1), SALLY_ACTIONS_ABI_V1,
        Api::Register, Api::Unregister, Api::Context, Api::Capture, Api::Query, Api::Invoke, Api::Key,
        Api::Bindings, Api::Shortcut, Api::Palette, Api::Dynamic, Api::CaptureMain, Api::InvokeMain, Api::CaptureTarget, Api::PostTarget, Api::CapturePanel, Api::InvokePanel, Api::PanelCommand, Api::DestinationCapture, Api::DestinationRead, Api::DestinationComplete, Api::Omission};
    return table;
}

NativePluginActionService::NativePluginActionService(std::shared_ptr<ActionDispatcher> dispatcher, HWND main,
    SourcePublisher publisher, std::uint16_t language, MessagePoster poster)
    : State(std::make_shared<Impl>(std::move(dispatcher), main, std::move(publisher), language, std::move(poster)))
{
    State->CreateBroker();
}

NativePluginActionService::~NativePluginActionService()
{
    StopPublishing();
    // Built-in connections have no DLL Disconnect export to retire their route.
    auto& routes = Impl::Routes();
    std::lock_guard<std::mutex> lock(State->Mutex);
    std::lock_guard<std::mutex> directory(routes.Mutex);
    for (const auto& pair : State->Connections)
        if (pair.second->Builtin) routes.Services.erase(pair.first);
}

bool NativePluginActionService::Connect(const std::wstring& owner, const std::wstring& path, HMODULE module,
    const std::shared_ptr<PluginActionLifetime>& lifetime, TargetPoster targetPoster, const std::wstring& displayName)
{
    if (GetCurrentThreadId() != State->MainThread || !module || !lifetime)
        return false;
    const auto connect = reinterpret_cast<SallyPluginConnectActionsV1Fn>(GetProcAddress(module, SALLY_ACTIONS_EXPORT_NAME));
    if (!connect) return false;
    const auto identity = lifetime->Read();
    auto loading = lifetime->AcquireConnecting(GetCurrentThreadId());
    if (!loading) loading = lifetime->AcquireCurrent(GetCurrentThreadId());
    if (!loading || !identity.Connection) return false;
    PluginActionMetadata metadata;
    if (ReadPluginActionResources(path, State->Language, metadata).Status != PluginResourceStatus::Loaded)
        return false;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        if (!State->Publishing || State->Connections.count(identity.Connection)) return false;
    }
    if (!State->PublishSource({owner, metadata, identity.Connection, displayName})) return false;
    auto connection = std::make_shared<Impl::Connection>();
    connection->Owner = owner;
    connection->DisplayName = displayName;
    connection->Module = module;
    connection->Lifetime = lifetime;
    connection->PostTarget = std::move(targetPoster);
    connection->Id = identity.Connection;
    if (!State->Advance(connection)) return false;
    connection->Thread = GetCurrentThreadId();
    connection->Declared = std::make_shared<const PluginActionMetadata>(std::move(metadata));
    for (const auto& action : connection->Declared->Actions)
        connection->StaticActions.insert(action.MenuCommand ? PluginMenuActionId(owner, *action.MenuCommand) : PluginResourceActionId(owner, action.Definition.Id));
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        if (!State->Publishing) return false;
        State->Connections.emplace(connection->Id, connection);
    }
    bool routed = false;
    try
    {
        auto& directory = Impl::Routes();
        std::lock_guard<std::mutex> lock(directory.Mutex);
        routed = directory.Services.emplace(connection->Id, State).second;
    }
    catch (...)
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        State->Connections.erase(connection->Id);
        throw;
    }
    if (!routed)
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        State->Connections.erase(connection->Id);
        return false;
    }
    SallyActionPluginV1 plugin{};
    plugin.Size = sizeof(plugin);
    plugin.Version = SALLY_ACTIONS_ABI_V1;
    SallyActionStatusV1 status;
    try { status = connect(&Impl::Table(), connection->Id, &plugin); }
    catch (...) { status = SALLY_ACTION_INTERNAL_ERROR; }
    if (status == SALLY_ACTION_OK && Header(&plugin) && connection->Status == Impl::Phase::Connecting &&
        (lifetime->Read().Status == PluginActionLifetime::Phase::Connecting || lifetime->Read().Status == PluginActionLifetime::Phase::Serving))
    {
        connection->Plugin = plugin;
        connection->Plugin.Size = sizeof(plugin);
        connection->Connected = true;
        return true;
    }
    connection->Status = Impl::Phase::Failed;
    State->Advance(connection);
    for (const auto& endpoint : State->Targets(connection->Id))
    {
        endpoint->Closing = true;
        State->Cleanup(endpoint);
    }
    {
        auto& directory = Impl::Routes();
        std::lock_guard<std::mutex> lock(directory.Mutex);
        directory.Services.erase(connection->Id);
    }
    // Never call a failed/incompatible output table's Disconnect pointer.
    // Tracked windows still pin their original procedures until legacy Release.
    return false;
}

bool NativePluginActionService::BuiltinConnection(const std::wstring& family, SallyActionHostV1& host, std::uint64_t& id)
{
    host = {}; id = 0;
    if (family != L"core.viewer" && family != L"core.find") return false;
    const auto state = State;
    const auto generation = state->Dispatcher->Read();
    if (!generation || !generation->Catalogue->Graph().Contains(family)) return false;
    PluginActionMetadata metadata;
    std::set<std::wstring> contexts{family};
    for (const auto& pair : generation->Catalogue->All())
        for (const auto& context : pair.second.Contexts)
            if (context == family || context.compare(0, family.size() + 1, family + L".") == 0)
            {
                metadata.Actions.push_back({pair.second, {}, {}});
                contexts.insert(context);
                break;
            }
    // Leaf input contexts may exist only in default/user bindings. Their
    // owning action applies at the dialog root, so action scopes alone are not
    // a complete endpoint context inventory.
    for (const auto& entry : generation->Catalogue->Graph().SubtreeIntervals())
        if (entry.first == family || entry.first.compare(0, family.size() + 1, family + L".") == 0)
            contexts.insert(entry.first);
    for (const auto& context : contexts)
    {
        const auto outward = generation->Catalogue->Graph().Outward(context);
        metadata.Contexts.push_back({context, context == family || outward.size() < 2 ? std::wstring{} : outward[1]});
    }
    if (ResolvePluginActionResourceText(HInstance, state->Language, metadata) != PluginResourceStatus::Loaded) return false;
    std::lock_guard<std::mutex> lock(state->Mutex);
    if (!state->Publishing) return false;
    for (const auto& pair : state->Connections)
        if (pair.second->Builtin && pair.second->Owner == family && pair.second->Status == Impl::Phase::Serving)
        { id = pair.first; break; }
    if (!id)
    {
        auto connection = std::make_shared<Impl::Connection>();
        connection->Builtin = true; connection->Owner = family; connection->Module = HInstance;
        connection->Lifetime = std::make_shared<PluginActionLifetime>();
        if (!connection->Lifetime->BeginConnection() || !connection->Lifetime->CommitConnection()) return false;
        connection->Id = connection->Lifetime->Read().Connection;
        if (!state->Advance(connection)) return false;
        connection->Thread = state->MainThread; connection->Connected = true; connection->Status = Impl::Phase::Serving;
        connection->Declared = std::make_shared<const PluginActionMetadata>(std::move(metadata));
        for (const auto& row : connection->Declared->Actions) connection->StaticActions.insert(row.Definition.Id);
        state->Connections.emplace(connection->Id, connection);
        try
        {
            auto& routes = Impl::Routes();
            std::lock_guard<std::mutex> directory(routes.Mutex);
            if (!routes.Services.emplace(connection->Id, state).second) { state->Connections.erase(connection->Id); return false; }
        }
        catch (...) { state->Connections.erase(connection->Id); throw; }
        id = connection->Id;
    }
    host = Impl::Table();
    host.ReplaceDynamicActions = nullptr;
    host.CaptureMainMenuOrigin = nullptr; host.InvokeMainMenuOrigin = nullptr;
    host.CaptureMainTargetOrigin = nullptr; host.PostMainTargetCommand = nullptr;
    host.CaptureMainPanelOrigin = nullptr; host.InvokeMainPanelOrigin = nullptr;
    host.InvokeMainPanelCommand = nullptr;
    host.CaptureDestination = nullptr; host.ReadDestination = nullptr; host.CompleteDestination = nullptr; host.ReportOperationOmission = nullptr;
    return true;
}

std::optional<Origin> NativePluginActionService::DecodeBuiltinOrigin(HWND window, const SallyActionOriginV1& encoded)
{
    const auto endpoint = State->Find(encoded.Connection, encoded.Endpoint);
    if (!endpoint || !endpoint->Owner->Builtin || endpoint->Target->Handle != window ||
        endpoint->Target->Thread != GetCurrentThreadId()) return {};
    Origin origin;
    if (State->Decode(endpoint, &encoded, origin) != SALLY_ACTION_OK || !State->Validate(endpoint, origin)) return {};
    return origin;
}
bool NativePluginActionService::InvalidateBuiltinEndpoint(HWND window, std::uint64_t token)
{
    std::shared_ptr<Impl::Endpoint> endpoint;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        const auto found = State->Endpoints.find(token);
        if (found != State->Endpoints.end()) endpoint = found->second;
    }
    return endpoint && endpoint->Owner->Builtin && endpoint->Target->Handle == window &&
        endpoint->Target->Thread == GetCurrentThreadId() && !endpoint->Closing && !endpoint->Target->Dead &&
        State->Dispatcher->Invalidate(token);
}

void NativePluginActionService::Commit(std::uint64_t id)
{
    const auto connection = State->Find(id);
    if (!connection || !connection->Connected || connection->Status != Impl::Phase::Connecting ||
        connection->Lifetime->Read().Status != PluginActionLifetime::Phase::Serving)
        return;
    connection->Status = Impl::Phase::Serving;
    NotifyBindingsChanged();
}

void NativePluginActionService::BeginQuiesce(std::uint64_t id)
{
    const auto connection = State->Find(id);
    if (!connection) return;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        if (connection->Status == Impl::Phase::Serving || connection->Status == Impl::Phase::Connecting)
        {
            connection->Status = Impl::Phase::Paused;
            State->Advance(connection);
        }
        State->Pending.erase(id);
        for (auto request = State->MainTargetRequests.begin(); request != State->MainTargetRequests.end();)
            if (request->second.Connection == id) request = State->MainTargetRequests.erase(request); else ++request;
        for (auto request = State->MainMenuRequests.begin(); request != State->MainMenuRequests.end();)
            if (request->second.Connection == id) request = State->MainMenuRequests.erase(request); else ++request;
        for (auto request = State->DestinationRequests.begin(); request != State->DestinationRequests.end();)
            if (request->second.Connection == id) request = State->DestinationRequests.erase(request); else ++request;
        for (auto edit = State->Edits.begin(); edit != State->Edits.end();)
            if (edit->second.Target->Owner->Id == id) edit = State->Edits.erase(edit);
            else ++edit;
        connection->DynamicPending = false;
    }
    for (const auto& endpoint : State->Targets(id))
    {
        State->Dispatcher->Quiesce(endpoint->Id, std::chrono::milliseconds(0));
        State->ClosePalette(endpoint);
        State->Wake(endpoint->Target->Handle, PluginActionBindingsMessage, endpoint->Target->Cookie);
    }
}

bool NativePluginActionService::Drain(std::uint64_t id)
{
    const auto connection = State->Find(id);
    bool drained = !connection || connection->ActivePanelCommands == 0;
    for (const auto& endpoint : State->Targets(id))
        if (endpoint->ActiveCallbacks || !State->Dispatcher->Quiesce(endpoint->Id, std::chrono::milliseconds(0))) drained = false;
    return drained;
}

void NativePluginActionService::Restore(std::uint64_t id)
{
    const auto connection = State->Find(id);
    if (!connection || !connection->Connected || connection->Status != Impl::Phase::Paused ||
        connection->Lifetime->Read().Status != PluginActionLifetime::Phase::Serving)
        return;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        if (!State->Advance(connection)) return;
        connection->Status = Impl::Phase::Serving;
    }
    for (const auto& endpoint : State->Targets(id))
        if (!endpoint->Closing)
            State->Dispatcher->Restore(endpoint->Id);
    NotifyBindingsChanged();
}

bool NativePluginActionService::HasLiveWindows(std::uint64_t id) const
{
    std::lock_guard<std::mutex> lock(State->Mutex);
    for (const auto& pair : State->Windows)
        if (!pair.second->Dead && pair.second->Connections.count(id)) return true;
    return false;
}

bool NativePluginActionService::Disconnect(std::uint64_t id)
{
    const auto connection = State->Find(id);
    if (!connection) return true;
    if (connection->Thread != GetCurrentThreadId()) return false;
    BeginQuiesce(id);
    if (!Drain(id) || HasLiveWindows(id)) return false;
    auto teardown = connection->Lifetime->AcquireQuiescing(GetCurrentThreadId());
    if (!teardown) return false;
    for (const auto& endpoint : State->Targets(id))
    {
        endpoint->Closing = true;
        State->Cleanup(endpoint);
    }
    if (!State->Targets(id).empty()) return false;
    if (connection->Connected && connection->Plugin.Disconnect)
    {
        try { connection->Plugin.Disconnect(connection->Plugin.UserData); }
        catch (...) { connection->Lifetime->RetainUntilExit(); return false; }
    }
    connection->Connected = false;
    connection->Status = Impl::Phase::Disconnected;
    {
        auto& directory = Impl::Routes();
        std::lock_guard<std::mutex> lock(directory.Mutex);
        directory.Services.erase(id);
    }
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        State->Connections.erase(id);
        State->Pending.erase(id);
    }
    return true;
}

void NativePluginActionService::NotifyBindingsChanged()
{
    std::vector<std::shared_ptr<Impl::Window>> windows;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        for (const auto& pair : State->Windows) windows.push_back(pair.second);
    }
    for (const auto& window : windows)
        if (!window->Dead) State->Wake(window->Handle, PluginActionBindingsMessage, window->Cookie);
}

void NativePluginActionService::Impl::DeliverMetadata()
{
    if (GetCurrentThreadId() != MainThread) return;
    std::map<std::uint64_t, PendingMetadata> pending;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        if (!Publishing) return;
        pending.swap(Pending);
    }
    for (auto& pair : pending)
    {
        const auto& connection = pair.second.Owner;
        if (connection->Status != Phase::Serving || connection->Generation != pair.second.Generation) continue;
        auto lease = connection->Lifetime->AcquireCurrent(GetCurrentThreadId());
        if (!lease) continue;
        bool published = false;
        try { published = PublishSource({connection->Owner, std::move(pair.second.Metadata), connection->Id, connection->DisplayName}); }
        catch (...) {}
        if (connection->Generation == pair.second.Generation)
        {
            connection->DynamicRejected = !published;
            connection->DynamicPending = false;
        }
    }
    std::vector<std::shared_ptr<Window>> windows;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        for (const auto& pair : Windows) windows.push_back(pair.second);
    }
    for (const auto& window : windows)
        if (!window->Dead) Wake(window->Handle, PluginActionBindingsMessage, window->Cookie);
}

void NativePluginActionService::DeliverMetadata() { State->DeliverMetadata(); }

void NativePluginActionService::StopPublishing()
{
    std::vector<std::uint64_t> connections;
    std::shared_ptr<const SourcePublisher> retiredPublisher;
    std::shared_ptr<const PalettePresenter> retiredPalette;
    std::shared_ptr<const ShortcutEditor> retiredEditor;
    std::shared_ptr<const EditorActivation> retiredActivation;
    {
        std::unique_lock<std::mutex> lock(State->Mutex);
        State->Publishing = false;
        retiredPublisher = std::move(State->Publisher);
        retiredPalette = std::move(State->Palette);
        retiredEditor = std::move(State->Editor);
        retiredActivation = std::move(State->ActivationPresenter);
        State->Edits.clear();
        State->MainMenuRequests.clear();
        State->DestinationRequests.clear();
        State->MainTargetRequests.clear();
        for (const auto& pair : State->Windows) pair.second->Activation.reset();
        State->Pending.clear();
        for (const auto& pair : State->Connections) connections.push_back(pair.first);
        // Publication always executes on MainThread. Other callers must wait
        // for its pinned callable/captures before releasing their owner. A
        // reentrant owner-thread stop cannot wait for its own callback; native
        // publishers therefore pin their owner for the duration of each call.
        if (GetCurrentThreadId() != State->MainThread)
            State->PublicationDrained.wait(lock, [&] { return State->ActivePublications == 0; });
    }
    for (const auto id : connections) BeginQuiesce(id);
    if (State->Broker)
    {
        if (GetCurrentThreadId() == State->MainThread) DestroyWindow(State->Broker);
        else PostMessageW(State->Broker, WM_CLOSE, 0, 0);
    }
}

void NativePluginActionService::SetShortcutEditor(ShortcutEditor editor)
{
    auto replacement = editor ? std::make_shared<const ShortcutEditor>(std::move(editor)) : nullptr;
    std::shared_ptr<const ShortcutEditor> retired;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        retired = std::move(State->Editor);
        State->Editor = std::move(replacement);
    }
}

void NativePluginActionService::SetEditorActivation(EditorActivation activation)
{
    auto replacement = std::make_shared<const EditorActivation>(std::move(activation));
    std::shared_ptr<const EditorActivation> retired;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        retired = std::move(State->ActivationPresenter);
        State->ActivationPresenter = std::move(replacement);
    }
}

void NativePluginActionService::SetPalettePresenter(PalettePresenter presenter)
{
    auto replacement = presenter ? std::make_shared<const PalettePresenter>(std::move(presenter)) : nullptr;
    std::shared_ptr<const PalettePresenter> retired;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        retired = std::move(State->Palette);
        State->Palette = std::move(replacement);
    }
}
}

void sally::commands::NativePluginActionService::SetMainMenuTransport(MainMenuTransport transport)
{
    auto replacement = std::make_shared<const MainMenuTransport>(std::move(transport));
    std::shared_ptr<const MainMenuTransport> retired;
    {
        std::lock_guard<std::mutex> lock(State->Mutex);
        retired = std::move(State->MainMenus);
        State->MainMenus = std::move(replacement);
        State->MainMenuRequests.clear();
        State->DestinationRequests.clear();
        State->MainTargetRequests.clear();
    }
}
