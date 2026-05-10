#pragma once
#include "NodeTypes.hpp"

namespace tango {

// Node capability descriptor — the C++ equivalent of Jive's per-node
// getAction() contract.
//
// In Jive, each TangoNode subclass overrides getAction() to return the subset
// of Action constants it supports, and execAction() to execute them. The
// TreePanel context menu is assembled dynamically by asking the selected node
// what it can do.
//
// Deviation from Jive: we use a plain struct + one free function
// (capabilities_for) instead of virtual dispatch. Reasons:
//  - Nodes in boogie are data (std::variant in NodeTypes.hpp); adding virtual
//    methods would require them to be class instances on the heap.
//  - All capability logic stays in one place (NodeCapabilities.cpp) rather
//    than scattered across seven TreePanel subclass files.
//  - The struct can be intersected cheaply with operator& for multi-select.
//
// The struct serves two surfaces:
//  1. Tree context menu (TreeView.cpp) — which items to show.
//  2. Property inspector write controls (PropertyInspector.cpp, Phase 3.2) —
//     which editing affordances to enable.
// Jive keeps these separate (tree getAction() vs PropertyPanel's own buttons).
// We unify them; the capability name makes the surface intent clear.

struct NodeCapabilities {

    // ── Property surface ──────────────────────────────────────────────────
    // Sourced from Jive's PropertyNode.getAction():
    //   ACTION_COPY, ACTION_PASTE, ACTION_VIEW_HISTORY, ACTION_SAVE_PROP
    // and from the individual property-inspector write buttons.

    bool has_properties  { false }; // node type has a property inspector surface
    bool can_edit_props  { false }; // inline edit existing + add new-property row (Phase 3.2)
    bool can_delete_prop { false }; // delete a selected property row
    bool can_rename_prop { false }; // rename a property key (F2 in Jive)
    bool can_copy_props  { false }; // ACTION_COPY: copy all visible props to clipboard
    bool can_paste_props { false }; // ACTION_PASTE: paste from Jive-compatible clipboard
    bool can_save_props  { false }; // ACTION_SAVE_PROP / ACTION_SAVESERVER: export to file
    // Deviation: Jive disables VIEW_HISTORY when readOnly (PropertyNode.getAction()
    // returns empty[] when readOnly). We always allow history since it is a
    // read-only operation and disabling it is surprising to operators.
    bool can_view_history{ false }; // ACTION_VIEW_HISTORY: open history panel

    // ── Tree-node write ops ───────────────────────────────────────────────
    // Sourced from each TreePanel subclass node's getAction().

    bool can_delete      { false }; // ACTION_DELETE        (allowMultiple=true)
    bool can_rename      { false }; // ACTION_RENAME
    bool can_add_device  { false }; // ACTION_ADDDEVICE / ACTION_DEVICESWIZ
    bool can_add_class   { false }; // ACTION_ADDCLASS  / ACTION_CLASSWIZ
    bool can_add_attribute{ false}; // ACTION_ADDCLASSATT (class attribute config)
    bool can_define_alias{ false }; // ACTION_DEFALIAS: assign device alias
    // ACTION_MOVE_SERVER: move a server instance to a different host.
    // Not "rename" — the server name stays; the host assignment changes.
    bool can_move        { false }; // ACTION_MOVE_SERVER

    // ── Navigation cross-links ────────────────────────────────────────────
    // Never gated by read_only (they are read-only operations).

    bool can_jump_device { false }; // ACTION_GOTODEVNODE: jump to Device tab
    bool can_jump_server { false }; // ACTION_GOTOSERVNODE: jump to Server tab
    bool can_jump_admin  { false }; // ACTION_GOTOADMINNODE / ACTION_TESTADMIN

    // ── Runtime / admin ops ───────────────────────────────────────────────
    // start/stop/restart come from Jive's HostCollection ServerNode.
    // In the Server tab, Jive's InstanceNode does NOT have these — Astor
    // controls the daemon lifecycle, not Jive directly.
    // We add them here so the Collection tab (Phase 2.4) can enable them
    // by constructing a capabilities struct with can_start=true; the Server
    // tab leaves them false.
    bool can_start       { false }; // ACTION_START_SERVER
    bool can_stop        { false }; // ACTION_STOP_SERVER
    bool can_restart     { false }; // ACTION_RESTART (device) / ACTION_RESTART_SERVER
    bool can_monitor     { false }; // ACTION_MONITORDEV  (allowMultiple=true)
    bool can_test        { false }; // ACTION_TESTDEV     (allowMultiple=true)

    // ── Bulk subtree selection ────────────────────────────────────────────
    // Jive's ACTION_SELECT_PROP / SELECT_POLLING / etc. on DomainNode and
    // FamilyNode. Drive SelectionSet bulk-staging for all devices below a
    // domain or family node.
    bool can_select_subtree_props   { false }; // ACTION_SELECT_PROP
    bool can_select_subtree_polling { false }; // ACTION_SELECT_POLLING
    bool can_select_subtree_events  { false }; // ACTION_SELECT_EVENT
    bool can_select_subtree_attconf { false }; // ACTION_SELECT_ATTCONF
    bool can_select_subtree_logging { false }; // ACTION_SELECT_LOGGING

    // ── Misc ──────────────────────────────────────────────────────────────
    bool can_find_usage  { false }; // ACTION_FIND_USAGE: query __SubDevices
    // Copy the display name of this node to the clipboard. Enabled for all
    // non-root, non-placeholder nodes (loading/error nodes do not get it).
    bool can_copy_name   { false };

    // ─────────────────────────────────────────────────────────────────────
    // Helpers

    // Returns true if any capability is set (used to decide whether to open
    // a context menu at all).
    bool any() const noexcept {
        return has_properties || can_edit_props || can_delete_prop || can_rename_prop
            || can_copy_props || can_paste_props || can_save_props || can_view_history
            || can_delete || can_rename || can_add_device || can_add_class
            || can_add_attribute || can_define_alias || can_move
            || can_jump_device || can_jump_server || can_jump_admin
            || can_start || can_stop || can_restart || can_monitor || can_test
            || can_select_subtree_props || can_select_subtree_polling
            || can_select_subtree_events || can_select_subtree_attconf
            || can_select_subtree_logging
            || can_find_usage || can_copy_name;
    }

    // Returns a copy retaining only the capabilities that are safe to run
    // when multiple nodes are selected simultaneously.
    // Mirrors Jive's allowMultiple=true action set:
    //   ACTION_DELETE, ACTION_SAVESERVER, ACTION_MONITORDEV, ACTION_TESTDEV
    // All single-node-only operations are zeroed.
    NodeCapabilities for_multi_select() const noexcept {
        NodeCapabilities m;
        m.can_delete     = can_delete;    // allowMultiple=true
        m.can_save_props = can_save_props; // ACTION_SAVESERVER: allowMultiple=true
        m.can_monitor    = can_monitor;   // allowMultiple=true
        m.can_test       = can_test;      // allowMultiple=true
        // Deviation: we also allow start/stop/restart in multi-select since
        // the AdminActions layer already handles batched per-target execution.
        m.can_start   = can_start;
        m.can_stop    = can_stop;
        m.can_restart = can_restart;
        return m;
    }

    // Intersection — used to build multi-select context menus.
    // Mirrors Jive's hasMultiple[] counting loop in TreePanel.mousePressed():
    // an action is shown only when ALL selected nodes declare it.
    NodeCapabilities operator&(const NodeCapabilities& o) const noexcept {
        NodeCapabilities r;
#define ISECT(field) r.field = field && o.field
        ISECT(has_properties);
        ISECT(can_edit_props);   ISECT(can_delete_prop); ISECT(can_rename_prop);
        ISECT(can_copy_props);   ISECT(can_paste_props);
        ISECT(can_save_props);   ISECT(can_view_history);
        ISECT(can_delete);       ISECT(can_rename);
        ISECT(can_add_device);   ISECT(can_add_class);
        ISECT(can_add_attribute);ISECT(can_define_alias); ISECT(can_move);
        ISECT(can_jump_device);  ISECT(can_jump_server);  ISECT(can_jump_admin);
        ISECT(can_start);        ISECT(can_stop);          ISECT(can_restart);
        ISECT(can_monitor);      ISECT(can_test);
        ISECT(can_select_subtree_props);   ISECT(can_select_subtree_polling);
        ISECT(can_select_subtree_events);  ISECT(can_select_subtree_attconf);
        ISECT(can_select_subtree_logging);
        ISECT(can_find_usage);   ISECT(can_copy_name);
#undef ISECT
        return r;
    }
};

// Single dispatch function — the ONLY place that knows which node type gets
// which capabilities. read_only mirrors Jive's JiveUtils.readOnly guard that
// each node tests in its getAction() implementation.
//
// Capability source legend used in NodeCapabilities.cpp:
//   [S] TreePanelServer   [D] TreePanelDevice  [C] TreePanelClass
//   [A] TreePanelAlias    [T] TreePanelAttAlias [F] TreePanelFreeProperty
//   [H] TreePanelHostCollection                 [P] PropertyNode base
NodeCapabilities capabilities_for(const NodeData& node, bool read_only) noexcept;

}  // namespace tango
