#include "NodeCapabilities.hpp"

#include <type_traits>
#include <variant>

namespace tango {

NodeCapabilities capabilities_for(const NodeData& node, bool read_only) noexcept {
    return std::visit([read_only](const auto& n) noexcept -> NodeCapabilities {
        using T = std::decay_t<decltype(n)>;
        NodeCapabilities c;

        // ── Root / placeholder nodes ──────────────────────────────────────
        // Jive: root nodes have no getAction() override → return Action[0].
        if constexpr (std::is_same_v<T, ServerRootNode>
                   || std::is_same_v<T, CollectionRootNode>
                   || std::is_same_v<T, DeviceRootNode>
                   || std::is_same_v<T, ClassRootNode>
                   || std::is_same_v<T, AliasRootNode>
                   || std::is_same_v<T, AttributeAliasRootNode>
                   || std::is_same_v<T, FreePropertyRootNode>
                   || std::is_same_v<T, LoadingNode>
                   || std::is_same_v<T, ErrorNode>)
            return c;  // all false

        // ── ServerNameNode ────────────────────────────────────────────────
        // [S] ServerNode.getAction(): ACTION_RENAME only.
        if constexpr (std::is_same_v<T, ServerNameNode>) {
            c.can_rename    = !read_only;
            c.can_copy_name = true;
            return c;
        }

        // ── InstanceNode ──────────────────────────────────────────────────
        // [S] InstanceNode.getAction():
        //   readonly:  ACTION_TESTADMIN, ACTION_SAVESERVER
        //   writable: +ACTION_RENAME, ACTION_DELETE, ACTION_ADDCLASS,
        //              ACTION_CLASSWIZ, ACTION_UNEXPORT, ACTION_MOVE_SERVER,
        //              ACTION_DEV_DEPEND, ACTION_THREAD_POLL
        // Deviation: we surface start/stop/restart in the Server tab for operator
        // convenience. Jive gates these to the Collection tab only (Astor controls
        // the daemon lifecycle). They are admin ops, not DB writes, so not gated
        // by read_only.
        if constexpr (std::is_same_v<T, InstanceNode>) {
            c.can_jump_admin = true;     // ACTION_TESTADMIN (always)
            c.can_save_props = true;     // ACTION_SAVESERVER (always; export)
            c.can_copy_name  = true;
            c.can_start      = true;
            c.can_stop       = true;
            c.can_restart    = true;
            if (!read_only) {
                c.can_rename    = true;
                c.can_delete    = true;
                c.can_add_class = true;
                c.can_move      = true;  // ACTION_MOVE_SERVER
            }
            return c;
        }

        // ── ClassInServerNode ─────────────────────────────────────────────
        // [S] ClassNode.getAction():
        //   readonly:  empty
        //   writable:  ACTION_RENAME, ACTION_DELETE, ACTION_ADDDEVICE,
        //              ACTION_DEVICESWIZ, ACTION_SAVE_PROP
        if constexpr (std::is_same_v<T, ClassInServerNode>) {
            c.has_properties = true;
            c.can_copy_name  = true;
            if (!read_only) {
                c.can_rename     = true;
                c.can_delete     = true;
                c.can_add_device = true;
                c.can_save_props = true; // ACTION_SAVE_PROP: export class props
            }
            return c;
        }

        // ── DeviceInServerNode ────────────────────────────────────────────
        // [S] DeviceServerNode.getAction():
        //   readonly:  ACTION_MONITORDEV, ACTION_TESTDEV, ACTION_GOTODEVNODE,
        //              ACTION_FIND_USAGE
        //   writable: +ACTION_COPY, ACTION_PASTE, ACTION_RENAME, ACTION_DELETE,
        //              ACTION_DEFALIAS, ACTION_RESTART, ACTION_DEVICEWIZ,
        //              ACTION_LOG_VIEWER, ACTION_SAVE_PROP
        // [P] PropertyNode write controls added for has_properties.
        if constexpr (std::is_same_v<T, DeviceInServerNode>) {
            c.has_properties  = true;
            c.can_view_history = true;  // see deviation note in header
            c.can_monitor     = true;
            c.can_test        = true;
            c.can_jump_device = true;   // ACTION_GOTODEVNODE
            c.can_find_usage  = true;
            c.can_copy_name   = true;
            if (!read_only) {
                c.can_copy_props   = true;  // ACTION_COPY
                c.can_paste_props  = true;  // ACTION_PASTE
                c.can_rename       = true;
                c.can_delete       = true;
                c.can_define_alias = true;
                c.can_restart      = true;
                c.can_save_props   = true;
                c.can_edit_props   = true;  // [P]
                c.can_delete_prop  = true;  // [P]
                c.can_rename_prop  = true;  // [P]
            }
            return c;
        }

        // ── DeviceDomainNode / DeviceFamilyNode ───────────────────────────
        // [D] DomainNode / FamilyNode.getAction():
        //   ACTION_SELECT_PROP, ACTION_SELECT_POLLING, ACTION_SELECT_EVENT,
        //   ACTION_SELECT_ATTCONF, ACTION_SELECT_LOGGING
        //   (no read_only gate — these are selection ops, not writes)
        if constexpr (std::is_same_v<T, DeviceDomainNode>
                   || std::is_same_v<T, DeviceFamilyNode>) {
            c.can_select_subtree_props   = true;
            c.can_select_subtree_polling = true;
            c.can_select_subtree_events  = true;
            c.can_select_subtree_attconf = true;
            c.can_select_subtree_logging = true;
            c.can_copy_name = true;
            return c;
        }

        // ── DeviceMemberNode ──────────────────────────────────────────────
        // [D] DeviceNode.getAction():
        //   readonly:  ACTION_MONITORDEV, ACTION_TESTDEV, ACTION_GOTOSERVNODE,
        //              ACTION_GOTOADMINNODE, ACTION_FIND_USAGE
        //   writable: +ACTION_COPY, ACTION_PASTE, ACTION_DELETE, ACTION_DEFALIAS,
        //              ACTION_RESTART, ACTION_LOG_VIEWER, ACTION_DEVICEWIZ,
        //              ACTION_SAVE_PROP
        if constexpr (std::is_same_v<T, DeviceMemberNode>) {
            c.has_properties  = true;
            c.can_view_history = true;
            c.can_monitor     = true;
            c.can_test        = true;
            c.can_jump_server = true;   // ACTION_GOTOSERVNODE
            c.can_jump_admin  = true;   // ACTION_GOTOADMINNODE
            c.can_find_usage  = true;
            c.can_copy_name   = true;
            if (!read_only) {
                c.can_copy_props   = true;
                c.can_paste_props  = true;
                c.can_delete       = true;
                c.can_define_alias = true;
                c.can_restart      = true;
                c.can_save_props   = true;
                c.can_edit_props   = true;
                c.can_delete_prop  = true;
                c.can_rename_prop  = true;
            }
            return c;
        }

        // ── ClassNameNode ─────────────────────────────────────────────────
        // [C] ClassNode.getAction():
        //   readonly:  empty
        //   writable:  ACTION_SAVE_PROP
        // [P] PropertyNode write controls added for has_properties.
        if constexpr (std::is_same_v<T, ClassNameNode>) {
            c.has_properties  = true;
            c.can_view_history = true;
            c.can_copy_name   = true;
            if (!read_only) {
                c.can_save_props   = true;
                c.can_edit_props   = true;
                c.can_delete_prop  = true;
                c.can_rename_prop  = true;
                c.can_copy_props   = true;
                c.can_paste_props  = true;
            }
            return c;
        }

        // ── DeviceInClassNode ─────────────────────────────────────────────
        // [C] DeviceNode.getAction():
        //   readonly:  ACTION_MONITORDEV, ACTION_TESTDEV, ACTION_GOTOSERVNODE
        //   writable: +ACTION_COPY, ACTION_PASTE, ACTION_DELETE, ACTION_DEFALIAS,
        //              ACTION_RESTART, ACTION_LOG_VIEWER, ACTION_SAVE_PROP
        if constexpr (std::is_same_v<T, DeviceInClassNode>) {
            c.has_properties  = true;
            c.can_view_history = true;
            c.can_monitor     = true;
            c.can_test        = true;
            c.can_jump_server = true;
            c.can_copy_name   = true;
            if (!read_only) {
                c.can_copy_props   = true;
                c.can_paste_props  = true;
                c.can_delete       = true;
                c.can_define_alias = true;
                c.can_restart      = true;
                c.can_save_props   = true;
                c.can_edit_props   = true;
                c.can_delete_prop  = true;
                c.can_rename_prop  = true;
            }
            return c;
        }

        // ── DeviceAliasNode ───────────────────────────────────────────────
        // [A] AliasNode.getAction():
        //   readonly:  ACTION_TESTDEV, ACTION_GOTODEVNODE
        //   writable: +ACTION_DELETE
        if constexpr (std::is_same_v<T, DeviceAliasNode>) {
            c.can_test        = true;
            c.can_jump_device = true;
            c.can_copy_name   = true;
            if (!read_only)
                c.can_delete = true;
            return c;
        }

        // ── AttributeAliasNode ────────────────────────────────────────────
        // [T] AliasNode.getAction():
        //   readonly:  ACTION_GOTODEVNODE (navigates to the owning device)
        //   writable: +ACTION_DELETE
        if constexpr (std::is_same_v<T, AttributeAliasNode>) {
            c.can_jump_device = true;
            c.can_copy_name   = true;
            if (!read_only)
                c.can_delete = true;
            return c;
        }

        // ── FreePropertyObjectNode ────────────────────────────────────────
        // [F] Jive has no distinct TreePanel node actions for free-property
        // objects; the TaskFreePropertyNode extends PropertyNode directly.
        // [P] PropertyNode.getAction():
        //   readonly:  empty
        //   writable:  ACTION_COPY, ACTION_PASTE, ACTION_VIEW_HISTORY,
        //              ACTION_SAVE_PROP
        if constexpr (std::is_same_v<T, FreePropertyObjectNode>) {
            c.has_properties  = true;
            c.can_view_history = true;
            c.can_copy_name   = true;
            if (!read_only) {
                c.can_copy_props   = true;
                c.can_paste_props  = true;
                c.can_save_props   = true;
                c.can_edit_props   = true;
                c.can_delete_prop  = true;
                c.can_rename_prop  = true;
            }
            return c;
        }

        // ── FreePropertyNameNode ──────────────────────────────────────────
        // Deviation: Jive has no single-property leaf node. We give it a
        // reduced property-surface capability set: single-row operations only.
        // No copy_all/paste_all/save since those operate on the full object.
        if constexpr (std::is_same_v<T, FreePropertyNameNode>) {
            c.has_properties  = true;
            c.can_view_history = true;
            c.can_copy_name   = true;
            if (!read_only) {
                c.can_edit_props  = true;
                c.can_delete_prop = true;
                c.can_rename_prop = true;
            }
            return c;
        }

        // ── DevicePropertiesTaskNode / SubDevicePropertiesTaskNode ─────────
        // [P] PropertyNode.getAction() (TaskDevicePropertyNode extends PropertyNode):
        //   readonly:  empty  (Jive disables all — we keep view_history, see header)
        //   writable:  ACTION_COPY, ACTION_PASTE, ACTION_VIEW_HISTORY,
        //              ACTION_SAVE_PROP
        if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>
                   || std::is_same_v<T, SubDevicePropertiesTaskNode>) {
            c.has_properties  = true;
            c.can_view_history = true;
            if (!read_only) {
                c.can_copy_props   = true;
                c.can_paste_props  = true;
                c.can_save_props   = true;
                c.can_edit_props   = true;
                c.can_delete_prop  = true;
                c.can_rename_prop  = true;
            }
            return c;
        }

        // ── ClassPropertiesTaskNode ───────────────────────────────────────
        // [P] TaskClassPropertyNode extends PropertyNode — same action set.
        if constexpr (std::is_same_v<T, ClassPropertiesTaskNode>) {
            c.has_properties  = true;
            c.can_view_history = true;
            if (!read_only) {
                c.can_copy_props   = true;
                c.can_paste_props  = true;
                c.can_save_props   = true;
                c.can_edit_props   = true;
                c.can_delete_prop  = true;
                c.can_rename_prop  = true;
            }
            return c;
        }

        // ── Runtime panel task nodes ──────────────────────────────────────
        // These task nodes open dedicated panels (Polling, Events, Logging,
        // AttributeConfig, Pipe) that have their own write controls.
        // No property surface; no tree-node write ops.
        if constexpr (std::is_same_v<T, DevicePollingTaskNode>
                   || std::is_same_v<T, DeviceEventTaskNode>
                   || std::is_same_v<T, DeviceAttributeConfigTaskNode>
                   || std::is_same_v<T, DeviceLoggingTaskNode>
                   || std::is_same_v<T, DevicePipeTaskNode>
                   || std::is_same_v<T, ClassAttributeConfigTaskNode>)
            return c;  // all false

        return c;  // unreachable; satisfies compiler
    }, node);
}

}  // namespace tango
