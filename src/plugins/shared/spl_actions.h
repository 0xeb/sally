// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_SPL_ACTIONS_H
#define SALLY_SPL_ACTIONS_H

// Optional alongside SDK 109. No historical C++ interface or vtable changes.
#define SALLY_ACTIONS_ABI_V1 1u
#define SALLY_ACTIONS_EXPORT_NAME "SallyPluginConnectActionsV1"
// Use RESOURCE_ID as the unquoted resource-script identifier. rc.exe preserves
// quotes from macro-expanded string names, which would produce a different ID.
#define SALLY_ACTIONS_RESOURCE_ID SALLYPLUGINACTIONSV1
#define SALLY_ACTIONS_RESOURCE_NAME "SALLYPLUGINACTIONSV1"
#define SALLY_ACTIONS_RESOURCE_NAME_W L"SALLYPLUGINACTIONSV1"
// Host-owned native palette windows carry their exact source HWND as a tag.
// Query may account for that palette disabling its owner, never another modal.
#define SALLY_ACTION_PALETTE_OWNER_PROPERTY L"Sally.Actions.Palette.OwnerV1"
// Updated helpers opt in per live source window. Older providers keep their
// initial availability snapshot and never receive disabled-owner live queries.
#define SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY L"Sally.Actions.Palette.LiveQueryV1"

#ifndef RC_INVOKED
#include <stdint.h>
#include <stddef.h>
// Suggested adapter for a declarative palette:true command. The flag selects
// the host service; this numeric value alone never changes dispatch semantics.
#define SALLY_ACTION_ADAPTER_PALETTE UINT64_MAX

#if defined(_WIN32)
#define SALLY_ACTION_CALL __stdcall
#else
#define SALLY_ACTION_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Every extensible table/record starts with Size and Version. Text and Key are
// fixed-layout leaf values; their enclosing record supplies the version.
// V1 accepts a larger Size,
// ignores its unknown tail, and rejects unknown versions/flag bits. Reserved
// fields must be zero. Metadata/table storage and input/output buffers are
// borrowed for the call; the receiver copies the supported table prefix and
// metadata it needs later. No STL, exception, allocator or buffer ownership
// crosses this ABI. Provider callback functions and their UserData remain valid
// through successful endpoint unregister/drain and connection Disconnect. The
// host retains those callback values, never the descriptor/table storage pointer.
#pragma pack(push, 8)
typedef uint32_t SallyActionStatusV1;
#define SALLY_ACTION_OK 0u
#define SALLY_ACTION_UNSUPPORTED 1u
#define SALLY_ACTION_INVALID_ARGUMENT 2u
#define SALLY_ACTION_WRONG_THREAD 3u
#define SALLY_ACTION_STALE_ORIGIN 4u
#define SALLY_ACTION_UNAVAILABLE 5u
#define SALLY_ACTION_QUIESCING 6u
#define SALLY_ACTION_OUT_OF_MEMORY 7u
#define SALLY_ACTION_BUFFER_TOO_SMALL 8u
#define SALLY_ACTION_QUEUED 9u
#define SALLY_ACTION_MISSING 10u
#define SALLY_ACTION_INTERNAL_ERROR 11u

#define SALLY_ACTION_UNHANDLED 0u
#define SALLY_ACTION_SUPPRESSED 1u
#define SALLY_ACTION_RESOLVED 2u

#define SALLY_ACTION_MOD_CONTROL 1u
#define SALLY_ACTION_MOD_SHIFT 2u
#define SALLY_ACTION_MOD_ALT 4u
#define SALLY_ACTION_MOD_EXTENDED 8u
#define SALLY_ACTION_INPUT_PROTECTED 1u
#define SALLY_ACTION_INPUT_REPEAT 2u
#define SALLY_ACTION_INPUT_COMPOSITION 4u
#define SALLY_ACTION_INPUT_ALTGR 8u

#define SALLY_ACTION_SOURCE_DIRECT 0u
#define SALLY_ACTION_SOURCE_KEYBOARD 1u
#define SALLY_ACTION_SOURCE_MENU 2u
#define SALLY_ACTION_SOURCE_TOOLBAR 3u
#define SALLY_ACTION_SOURCE_PALETTE 4u
#define SALLY_ACTION_AVAILABLE 1u
#define SALLY_ACTION_CHECKED 2u

// Length is UTF-16 code units, excluding a terminator. No terminator is required.
// Data may be null only for an empty string. Stable local IDs use ASCII identity
// syntax; translated labels, aliases and reasons use UTF-16.
typedef struct SallyActionTextV1
{
    const uint16_t* Data;
    uint32_t Length;
    uint32_t Reserved;
} SallyActionTextV1;

typedef struct SallyActionKeyV1
{
    uint16_t VirtualKey;
    uint16_t Modifiers;
} SallyActionKeyV1;

typedef struct SallyActionInputV1
{
    uint32_t Size;
    uint32_t Version;
    SallyActionKeyV1 Key;
    uint32_t Flags;
} SallyActionInputV1;

// The provider owns the interpretation of these values: document/tab/selection,
// view/tool state and other relevant generations. Capture must change them when
// a queued action would otherwise target different data. No pointer is persisted.
typedef struct SallyActionStateV1
{
    uint32_t Size;
    uint32_t Version;
    uint64_t Values[8];
} SallyActionStateV1;

// The original V1 origin prefix remains accepted by newer hosts. A provider
// supplying that size receives no modifier tail; CaptureOrigin never writes
// beyond its declared Size. Partial known tails are invalid.
#define SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE 136u

typedef struct SallyActionOriginV1
{
    uint32_t Size;
    uint32_t Version;
    uint64_t Connection;
    uint64_t ConnectionGeneration;
    uint64_t Endpoint;
    uint64_t EndpointGeneration;
    uint64_t CatalogueGeneration;
    uint64_t BindingGeneration;
    SallyActionStateV1 State;
    uint32_t Source;
    uint32_t Reserved;
    // Captured key parameters, not ambient GetKeyState at callback delivery.
    // Menu/toolbar/palette origins normally supply zero.
    uint32_t InputModifiers;
    uint32_t Reserved2;
} SallyActionOriginV1;

typedef struct SallyActionQueryV1
{
    uint32_t Size;
    uint32_t Version;
    uint32_t Flags;
    uint32_t Reserved;
    uint16_t* Reason;
    uint32_t ReasonCapacity;
    uint32_t ReasonLength;
} SallyActionQueryV1;

// Capture/Query/Execute/BindingsChanged run only on the endpoint's actual owning
// UI thread, with no service lock held and a DLL lifetime lease. Query writes a
// caller-owned reason buffer. On BUFFER_TOO_SMALL, ReasonLength reports required
// code units (no terminator); the host retries and revalidates the captured state.
typedef SallyActionStatusV1 (SALLY_ACTION_CALL* SallyActionCaptureV1)(void*, SallyActionStateV1*);
typedef SallyActionStatusV1 (SALLY_ACTION_CALL* SallyActionQueryCallbackV1)(void*, uint64_t, const SallyActionOriginV1*, SallyActionQueryV1*);
typedef SallyActionStatusV1 (SALLY_ACTION_CALL* SallyActionExecuteV1)(void*, uint64_t, const SallyActionOriginV1*);
typedef void (SALLY_ACTION_CALL* SallyActionBindingsChangedV1)(void*, uint64_t);

typedef struct SallyActionEndpointV1
{
    uint32_t Size;
    uint32_t Version;
    uint64_t Window;
    SallyActionTextV1 Context;
    void* UserData;
    SallyActionCaptureV1 Capture;
    SallyActionQueryCallbackV1 Query;
    SallyActionExecuteV1 Execute;
    SallyActionBindingsChangedV1 BindingsChanged;
    // Optional V1 tail: zero or an absent tail selects the original 136-byte
    // callback origin. A provider requesting sizeof(SallyActionOriginV1) opts
    // into modifier delivery. Callbacks may copy exactly the negotiated extent.
    uint32_t CallbackOriginSize;
    uint32_t Reserved;
} SallyActionEndpointV1;

typedef struct SallyActionBindingV1
{
    uint32_t Size;
    uint32_t Version;
    SallyActionTextV1 Context;
    SallyActionKeyV1 Key;
    uint32_t Reserved;
} SallyActionBindingV1;

// Additional dynamic menu actions, replacing the connection's entire previous
// additional set at a rebuild boundary. They cannot shadow resource declarations
// or introduce undeclared contexts. The host copies all strings/arrays in-call.
typedef struct SallyActionMetadataV1
{
    uint32_t Size;
    uint32_t Version;
    SallyActionTextV1 Id;
    uint64_t Adapter;
    uint32_t LabelResource;
    uint32_t CategoryResource;
    SallyActionTextV1 Label;
    SallyActionTextV1 Category;
    const SallyActionTextV1* Contexts;
    uint32_t ContextCount;
    uint32_t Reserved;
    // Pointer arrays allow each size-qualified descriptor to have its own
    // unknown tail without changing the stride of the next V1 element.
    const SallyActionBindingV1* const* Defaults;
    uint32_t DefaultCount;
    uint32_t AliasCount;
    const SallyActionTextV1* Aliases;
} SallyActionMetadataV1;

// SDK-independent fixed values for the native main-panel continuation.
#define SALLY_ACTION_MAIN_PANEL_SOURCE 1u
#define SALLY_ACTION_MAIN_PANEL_TARGET 2u
#define SALLY_ACTION_MAIN_PANEL_LEFT 3u
#define SALLY_ACTION_MAIN_PANEL_RIGHT 4u
// Synchronous on the main owner; UserData is borrowed only for this call.
// Implementations must catch exceptions before returning across the C boundary.
typedef SallyActionStatusV1 (SALLY_ACTION_CALL* SallyActionMainPanelCallbackV1)(void*, uint32_t);

// A synchronous, captured plugin-menu adapter for an explicit panel/session.
// The host selects the caller's canonical plugin-menu action identity. Query and
// Execute run on the main owner under a provider lease, with origin validation
// between callbacks. Both callbacks must return OK only for accepted work;
// callbacks/UserData are borrowed solely until InvokeMainPanelCommand returns.
// Only for an explicitly selected native menu item. The exact host-owned menu
// capture must already exist in the captured panel ticket. It never admits a
// keyboard shortcut past an unrelated menu, modal or tool capture.
#define SALLY_ACTION_PANEL_COMMAND_MENU_SELECTION 1u
typedef struct SallyActionMainPanelCommandV1
{
    uint32_t Size;
    uint32_t Version;
    uint32_t MenuCommand;
    uint32_t Flags;
    SallyActionMainPanelCallbackV1 Query;
    SallyActionMainPanelCallbackV1 Execute;
    void* UserData;
} SallyActionMainPanelCommandV1;

// Optional destination capability. Location kinds are disk=0, archive=1, FS=2.
// Required counts include NUL; writes occur only when BOTH buffers fit. Missing
// suggestions return UNAVAILABLE, Kind=UINT32_MAX and zero lengths, without fallback lookup.
// Capture optionally restricts plugin destinations to the supplied FS name (empty accepts any).
// Capture/Read run on the main UI thread; Complete may run on a worker. The ticket
// owns copied values, survives tab changes, and is consumed by Complete (0 cancels,
// 1 means FULL success; partial/error/cancel use 0). No historical SDK slots change.
typedef struct SallyActionDestinationBufferV1
{
    uint32_t Size, Version, Kind, Reserved;
    uint16_t* Primary;
    uint32_t PrimaryCapacity, PrimaryRequired;
    uint16_t* Secondary;
    uint32_t SecondaryCapacity, SecondaryRequired;
} SallyActionDestinationBufferV1;

typedef struct SallyActionHostV1
{
    uint32_t Size;
    uint32_t Version;
    // Register/Unregister/SetContext/Capture/HandleKey run on the endpoint owner
    // thread. Window must belong to this process and that calling thread.
    // Unregister stops admission immediately. QUEUED means an active callback
    // still owns UserData: keep it alive and retry after returning to the loop.
    // OK or MISSING on that connection/token confirms no callbacks remain.
    SallyActionStatusV1 (SALLY_ACTION_CALL* RegisterEndpoint)(uint64_t, const SallyActionEndpointV1*, uint64_t*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* UnregisterEndpoint)(uint64_t, uint64_t);
    SallyActionStatusV1 (SALLY_ACTION_CALL* SetContext)(uint64_t, uint64_t, SallyActionTextV1);
    SallyActionStatusV1 (SALLY_ACTION_CALL* CaptureOrigin)(uint64_t, uint64_t, uint32_t, SallyActionOriginV1*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* QueryAction)(uint64_t, uint64_t, SallyActionTextV1, const SallyActionOriginV1*, SallyActionQueryV1*);
    // Cross-thread Invoke copies a request and queues an opaque token/generation;
    // callbacks run only after delivery and revalidation on the owner thread.
    SallyActionStatusV1 (SALLY_ACTION_CALL* InvokeAction)(uint64_t, uint64_t, SallyActionTextV1, const SallyActionOriginV1*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* HandleKey)(uint64_t, uint64_t, const SallyActionInputV1*, uint32_t*);
    // Declarative menu-command local IDs use context "main"/"main.panel" and
    // resolve to that provider's canonical host menu bindings, including aliases.
    // These lookups read one immutable catalogue/binding generation. Capacity
    // and Required count elements/code units, never bytes. Output is caller-owned.
    SallyActionStatusV1 (SALLY_ACTION_CALL* GetBindings)(uint64_t, SallyActionTextV1, SallyActionTextV1, SallyActionKeyV1*, uint32_t, uint32_t*, uint64_t*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* FormatShortcut)(uint64_t, SallyActionTextV1, SallyActionTextV1, uint16_t*, uint32_t, uint32_t*, uint64_t*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* ShowPalette)(uint64_t, uint64_t, const SallyActionOriginV1*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* ReplaceDynamicActions)(uint64_t, const SallyActionMetadataV1* const*, uint32_t);
    // Optional tail, main UI thread only. Capture before entering a plugin menu
    // or posting its continuation. Invoke consumes the opaque ticket exactly
    // once; command 0 cancels. The original main panel/tab is revalidated.
    SallyActionStatusV1 (SALLY_ACTION_CALL* CaptureMainMenuOrigin)(uint64_t, uint64_t*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* InvokeMainMenuOrigin)(uint64_t, uint64_t, uint32_t);
    // Optional worker-safe target continuation. Capture before opening a source
    // palette/menu; Post consumes the ticket and queues a private SDK menu ID
    // (0..999999) against that exact main-window target. UINT32_MAX cancels.
    SallyActionStatusV1 (SALLY_ACTION_CALL* CaptureMainTargetOrigin)(uint64_t, uint64_t*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* PostMainTargetCommand)(uint64_t, uint64_t, uint32_t);
    // Optional exact-panel transport. Capture the selected native panel/tab
    // before a modal interaction. Invoke consumes the ticket, validates that
    // panel's semantic generation and runs the callback under a DLL lease.
    // It does not retarget on focus changes. A null callback cancels the ticket.
    SallyActionStatusV1 (SALLY_ACTION_CALL* CaptureMainPanelOrigin)(uint64_t, uint32_t, uint64_t*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* InvokeMainPanelOrigin)(uint64_t, uint64_t, SallyActionMainPanelCallbackV1, void*);
    // Optional tail. Consumes a CaptureMainPanelOrigin ticket, then submits the
    // named menu command through shared dispatch for that captured destination.
    SallyActionStatusV1 (SALLY_ACTION_CALL* InvokeMainPanelCommand)(uint64_t, uint64_t, const SallyActionMainPanelCommandV1*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* CaptureDestination)(uint64_t, uint32_t, SallyActionTextV1, uint32_t, SallyActionTextV1, uint64_t*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* ReadDestination)(uint64_t, uint64_t, SallyActionDestinationBufferV1*);
    SallyActionStatusV1 (SALLY_ACTION_CALL* CompleteDestination)(uint64_t, uint64_t, uint32_t, uint32_t, SallyActionTextV1, SallyActionTextV1);
    // UI thread only, while a synchronous archive operation is active. Worker
    // engines aggregate errors and report after joining. Preserves legacy BOOL.
    SallyActionStatusV1 (SALLY_ACTION_CALL* ReportOperationOmission)(uint64_t);
} SallyActionHostV1;
#define SALLY_ACTION_HOST_V1_OUTCOME_SIZE (offsetof(SallyActionHostV1, ReportOperationOmission) + sizeof(((SallyActionHostV1*)0)->ReportOperationOmission))
#define SALLY_ACTION_HOST_V1_COMMAND_SIZE offsetof(SallyActionHostV1, CaptureDestination)
#define SALLY_ACTION_HOST_V1_DESTINATION_SIZE (offsetof(SallyActionHostV1, CompleteDestination) + sizeof(((SallyActionHostV1*)0)->CompleteDestination))
#define SALLY_ACTION_HOST_V1_PANEL_SIZE offsetof(SallyActionHostV1, InvokeMainPanelCommand)
#define SALLY_ACTION_HOST_V1_TARGET_SIZE offsetof(SallyActionHostV1, CaptureMainPanelOrigin)
#define SALLY_ACTION_HOST_V1_MENU_SIZE offsetof(SallyActionHostV1, CaptureMainTargetOrigin)
#define SALLY_ACTION_HOST_V1_PREFIX_SIZE offsetof(SallyActionHostV1, CaptureMainMenuOrigin)

typedef struct SallyActionPluginV1
{
    uint32_t Size;
    uint32_t Version;
    void* UserData;
    // Called on the legacy connection thread after requests/endpoints have been
    // quiesced and drained. The provider must not throw or free host-owned data.
    void (SALLY_ACTION_CALL* Disconnect)(void*);
} SallyActionPluginV1;

// Export this exact undecorated name, also on x86. The host discovers it only
// after successful legacy SDK connection. Endpoint registrations made during
// this transaction cannot execute before commit; failure rolls them back.
typedef SallyActionStatusV1 (SALLY_ACTION_CALL* SallyPluginConnectActionsV1Fn)(const SallyActionHostV1*, uint64_t, SallyActionPluginV1*);

#pragma pack(pop)

// An older host never calls the export: the provider retains declared defaults.
// Once connected, SUPPRESSED must never reach a competing legacy handler. A
// quiesced/retired connection must not reactivate the old defaults on failure.

#ifdef __cplusplus
}
#endif
#endif // !RC_INVOKED
#endif // SALLY_SPL_ACTIONS_H
