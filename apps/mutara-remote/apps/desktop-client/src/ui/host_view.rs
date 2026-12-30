// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 MutaraOS Contributors

use gtk4::glib;
use gtk4::prelude::*;
use mutara_remote_host::ipc::DeviceSummary;
use mutara_remote_host::service_ctl::HostServiceState;
use remote_core::config::HostConfig;
use remote_core::network::{discover_network_interfaces, InterfaceKind};
use remote_core::permissions::PermissionsMask;
use std::cell::{Cell, RefCell};
use std::rc::Rc;

type DevicePermSlot = Rc<RefCell<Option<Box<dyn Fn(String, u32)>>>>;
type RevokeSlot = Rc<RefCell<Option<Box<dyn Fn(String)>>>>;
type AutostartSlot = Rc<RefCell<Option<Box<dyn Fn(bool)>>>>;
type SavePolicySlot = Rc<RefCell<Option<Box<dyn Fn(bool, u16, bool)>>>>;

#[derive(Clone)]
pub struct HostView {
    root: gtk4::Box,
    pub status_badge: gtk4::Label,
    pub host_summary_label: gtk4::Label,
    pub start_btn: gtk4::Button,
    pub stop_btn: gtk4::Button,
    pub refresh_btn: gtk4::Button,
    pub autostart_switch: gtk4::Switch,
    pub action_feedback_label: gtk4::Label,
    iface_list_box: gtk4::Box,
    pub code_pill: gtk4::Label,
    pub gen_code_btn: gtk4::Button,
    pub copy_code_btn: gtk4::Button,
    pub paired_count_label: gtk4::Label,
    paired_list_box: gtk4::Box,
    pub bind_mode_dropdown: gtk4::DropDown,
    pub port_entry: gtk4::Entry,
    pub allow_locked_check: gtk4::CheckButton,
    pub save_restart_btn: gtk4::Button,
    syncing_switch: Rc<Cell<bool>>,
    on_toggle_perm: DevicePermSlot,
    on_revoke: RevokeSlot,
    on_autostart: AutostartSlot,
    on_save_policy: SavePolicySlot,
}

impl HostView {
    pub fn new() -> Self {
        let root = gtk4::Box::new(gtk4::Orientation::Vertical, 0);
        root.set_hexpand(true);
        root.set_vexpand(true);

        let content = gtk4::Box::new(gtk4::Orientation::Vertical, 12);
        content.add_css_class("mr-page");
        content.set_hexpand(true);

        // Top 2-column grid: Service Control + Connect Phone/PC
        let top_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 12);
        top_row.set_homogeneous(true);
        top_row.set_hexpand(true);

        // Card 1: Remote Host Service Power & Autostart
        let svc_card = gtk4::Box::new(gtk4::Orientation::Vertical, 10);
        svc_card.add_css_class("mr-card");
        svc_card.set_hexpand(true);

        let svc_hdr_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let svc_hdr = gtk4::Label::new(Some("Remote Host Service"));
        svc_hdr.add_css_class("mr-section-title");
        svc_hdr.set_xalign(0.0);
        svc_hdr.set_hexpand(true);

        let status_badge = gtk4::Label::new(Some("Stopped"));
        status_badge.add_css_class("mr-badge-off");
        svc_hdr_row.append(&svc_hdr);
        svc_hdr_row.append(&status_badge);

        let host_summary_label = gtk4::Label::new(Some("Checking local host state..."));
        host_summary_label.add_css_class("mr-row-sub");
        host_summary_label.set_xalign(0.0);
        host_summary_label.set_wrap(true);
        host_summary_label.set_wrap_mode(gtk4::pango::WrapMode::WordChar);

        let power_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let start_btn = gtk4::Button::with_label("Start Remote");
        start_btn.add_css_class("mr-btn-primary");
        let stop_btn = gtk4::Button::with_label("Stop Remote");
        stop_btn.add_css_class("mr-btn-danger");
        let refresh_btn = gtk4::Button::with_label("Refresh");
        refresh_btn.add_css_class("mr-btn-ghost");
        power_row.append(&start_btn);
        power_row.append(&stop_btn);
        power_row.append(&refresh_btn);

        let autostart_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        autostart_row.add_css_class("mr-subrow");
        let autostart_lbl = gtk4::Label::new(Some("Auto-start on Login (systemd --user)"));
        autostart_lbl.add_css_class("mr-muted");
        autostart_lbl.set_xalign(0.0);
        autostart_lbl.set_hexpand(true);
        let autostart_switch = gtk4::Switch::new();
        autostart_switch.set_valign(gtk4::Align::Center);
        autostart_row.append(&autostart_lbl);
        autostart_row.append(&autostart_switch);

        let action_feedback_label = gtk4::Label::new(Some("Ready - Zero background timers"));
        action_feedback_label.add_css_class("mr-muted");
        action_feedback_label.set_xalign(0.0);
        action_feedback_label.set_wrap(true);
        action_feedback_label.set_wrap_mode(gtk4::pango::WrapMode::WordChar);

        svc_card.append(&svc_hdr_row);
        svc_card.append(&host_summary_label);
        svc_card.append(&power_row);
        svc_card.append(&autostart_row);
        svc_card.append(&action_feedback_label);

        // Card 2: Connect Phone / PC + One-Time Pairing Code
        let conn_card = gtk4::Box::new(gtk4::Orientation::Vertical, 10);
        conn_card.add_css_class("mr-card");
        conn_card.set_hexpand(true);

        let conn_hdr = gtk4::Label::new(Some("Connect Phone or PC"));
        conn_hdr.add_css_class("mr-section-title");
        conn_hdr.set_xalign(0.0);

        let conn_sub = gtk4::Label::new(Some(
            "Enter one of these endpoints on your phone or generate a 180s pairing code",
        ));
        conn_sub.add_css_class("mr-muted");
        conn_sub.set_xalign(0.0);
        conn_sub.set_wrap(true);
        conn_sub.set_wrap_mode(gtk4::pango::WrapMode::WordChar);

        let iface_list_box = gtk4::Box::new(gtk4::Orientation::Vertical, 6);

        let code_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let code_pill = gtk4::Label::new(Some("---- ----"));
        code_pill.add_css_class("mr-code-pill");
        code_pill.set_xalign(0.5);
        code_pill.set_hexpand(true);

        let copy_code_btn = gtk4::Button::with_label("Copy Code");
        copy_code_btn.add_css_class("mr-btn-ghost");

        let gen_code_btn = gtk4::Button::with_label("Generate Code");
        gen_code_btn.add_css_class("mr-btn-primary");

        code_row.append(&code_pill);
        code_row.append(&copy_code_btn);
        code_row.append(&gen_code_btn);

        conn_card.append(&conn_hdr);
        conn_card.append(&conn_sub);
        conn_card.append(&iface_list_box);
        conn_card.append(&code_row);

        top_row.append(&svc_card);
        top_row.append(&conn_card);

        // Card 3: Paired Devices on This Host
        let paired_card = gtk4::Box::new(gtk4::Orientation::Vertical, 10);
        paired_card.add_css_class("mr-card");

        let paired_hdr_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let paired_hdr = gtk4::Label::new(Some("Paired Devices on This Host"));
        paired_hdr.add_css_class("mr-section-title");
        paired_hdr.set_xalign(0.0);
        paired_hdr.set_hexpand(true);

        let paired_count_label = gtk4::Label::new(Some("0 devices"));
        paired_count_label.add_css_class("mr-muted");
        paired_hdr_row.append(&paired_hdr);
        paired_hdr_row.append(&paired_count_label);

        let paired_list_box = gtk4::Box::new(gtk4::Orientation::Vertical, 8);

        paired_card.append(&paired_hdr_row);
        paired_card.append(&paired_list_box);

        // Card 4: Network & Security Policy
        let policy_card = gtk4::Box::new(gtk4::Orientation::Vertical, 10);
        policy_card.add_css_class("mr-card");

        let policy_hdr = gtk4::Label::new(Some("Network & Security Policy"));
        policy_hdr.add_css_class("mr-section-title");
        policy_hdr.set_xalign(0.0);

        let policy_top_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let bind_lbl = gtk4::Label::new(Some("Bind Mode:"));
        bind_lbl.add_css_class("mr-muted");

        let bind_mode_dropdown = gtk4::DropDown::from_strings(&[
            "All Interfaces (Tailscale + Wi-Fi 0.0.0.0)",
            "Loopback Only (127.0.0.1)",
        ]);
        bind_mode_dropdown.set_selected(0);
        bind_mode_dropdown.set_hexpand(true);

        let port_lbl = gtk4::Label::new(Some("Port:"));
        port_lbl.add_css_class("mr-muted");

        let port_entry = gtk4::Entry::new();
        port_entry.add_css_class("mr-entry");
        port_entry.set_width_chars(6);
        port_entry.set_text("49420");

        policy_top_row.append(&bind_lbl);
        policy_top_row.append(&bind_mode_dropdown);
        policy_top_row.append(&port_lbl);
        policy_top_row.append(&port_entry);

        let policy_bottom_row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
        let allow_locked_check = gtk4::CheckButton::with_label("Allow Desktop When Locked");
        allow_locked_check.set_active(true);
        allow_locked_check.set_hexpand(true);

        let save_restart_btn = gtk4::Button::with_label("Save & Restart Service");
        save_restart_btn.add_css_class("mr-btn-primary");

        policy_bottom_row.append(&allow_locked_check);
        policy_bottom_row.append(&save_restart_btn);

        policy_card.append(&policy_hdr);
        policy_card.append(&policy_top_row);
        policy_card.append(&policy_bottom_row);

        content.append(&top_row);
        content.append(&paired_card);
        content.append(&policy_card);

        let scroller = gtk4::ScrolledWindow::builder()
            .hscrollbar_policy(gtk4::PolicyType::Never)
            .vscrollbar_policy(gtk4::PolicyType::Automatic)
            .propagate_natural_width(false)
            .hexpand(true)
            .vexpand(true)
            .child(&content)
            .build();
        root.append(&scroller);

        let syncing_switch = Rc::new(Cell::new(false));
        let on_toggle_perm: DevicePermSlot = Rc::new(RefCell::new(None));
        let on_revoke: RevokeSlot = Rc::new(RefCell::new(None));
        let on_autostart: AutostartSlot = Rc::new(RefCell::new(None));
        let on_save_policy: SavePolicySlot = Rc::new(RefCell::new(None));

        // Copy code click
        {
            let pill = code_pill.clone();
            let fb = action_feedback_label.clone();
            copy_code_btn.connect_clicked(move |btn| {
                let code = pill.text().to_string();
                if code.contains("----") {
                    fb.set_text("Generate a pairing code first.");
                    return;
                }
                WidgetExt::display(btn).clipboard().set_text(&code);
                fb.set_text("Copied pairing code to clipboard.");
            });
        }

        // Autostart switch click
        {
            let sync_flag = Rc::clone(&syncing_switch);
            let cb_auto = Rc::clone(&on_autostart);
            autostart_switch.connect_state_set(move |_, active| {
                if !sync_flag.get() {
                    if let Some(f) = cb_auto.borrow().as_ref() {
                        f(active);
                    }
                }
                glib::Propagation::Proceed
            });
        }

        // Save & restart policy click
        {
            let dd = bind_mode_dropdown.clone();
            let port_ent = port_entry.clone();
            let locked_chk = allow_locked_check.clone();
            let fb = action_feedback_label.clone();
            let cb_save = Rc::clone(&on_save_policy);
            save_restart_btn.connect_clicked(move |_| {
                let Ok(port) = port_ent.text().trim().parse::<u16>() else {
                    fb.set_text("Invalid port number (expected 1024..65535).");
                    return;
                };
                if port < 1024 {
                    fb.set_text("Port must be >= 1024 for unprivileged host service.");
                    return;
                }
                let all_ifaces = dd.selected() == 0;
                let allow_locked = locked_chk.is_active();
                if let Some(f) = cb_save.borrow().as_ref() {
                    f(all_ifaces, port, allow_locked);
                }
            });
        }

        Self {
            root,
            status_badge,
            host_summary_label,
            start_btn,
            stop_btn,
            refresh_btn,
            autostart_switch,
            action_feedback_label,
            iface_list_box,
            code_pill,
            gen_code_btn,
            copy_code_btn,
            paired_count_label,
            paired_list_box,
            bind_mode_dropdown,
            port_entry,
            allow_locked_check,
            save_restart_btn,
            syncing_switch,
            on_toggle_perm,
            on_revoke,
            on_autostart,
            on_save_policy,
        }
    }

    pub fn widget(&self) -> &gtk4::Box {
        &self.root
    }

    pub fn connect_toggle_device_permission<F: Fn(String, u32) + 'static>(&self, cb: F) {
        *self.on_toggle_perm.borrow_mut() = Some(Box::new(cb));
    }

    pub fn connect_revoke_device<F: Fn(String) + 'static>(&self, cb: F) {
        *self.on_revoke.borrow_mut() = Some(Box::new(cb));
    }

    pub fn connect_autostart_changed<F: Fn(bool) + 'static>(&self, cb: F) {
        *self.on_autostart.borrow_mut() = Some(Box::new(cb));
    }

    pub fn connect_save_policy<F: Fn(bool, u16, bool) + 'static>(&self, cb: F) {
        *self.on_save_policy.borrow_mut() = Some(Box::new(cb));
    }

    pub fn update_service_state(
        &self,
        svc: &HostServiceState,
        cfg: &HostConfig,
        host_device_id: &str,
        live_listen: Option<&str>,
    ) {
        let running = svc.ipc_reachable || svc.unit_active;
        if running {
            self.status_badge.set_text("Running");
            self.status_badge.remove_css_class("mr-badge-off");
            self.status_badge.add_css_class("mr-badge-ok");
        } else {
            self.status_badge.set_text("Stopped");
            self.status_badge.remove_css_class("mr-badge-ok");
            self.status_badge.add_css_class("mr-badge-off");
        }

        let listen_txt = live_listen
            .map(str::to_string)
            .or_else(|| cfg.bind_addresses.first().cloned())
            .unwrap_or_else(|| format!("127.0.0.1:{}", cfg.default_port));

        self.host_summary_label.set_text(&format!(
            "Host ID: {host_device_id} | Listen: {listen_txt} | {}",
            svc.status_note
        ));

        self.syncing_switch.set(true);
        self.autostart_switch.set_active(svc.unit_enabled);
        self.autostart_switch.set_sensitive(svc.autostart_supported);
        self.syncing_switch.set(false);

        let all_iface = cfg.allow_all_interfaces
            || cfg.bind_addresses.iter().any(|a| a.starts_with("0.0.0.0:"));
        self.bind_mode_dropdown.set_selected(u32::from(!all_iface));
        self.port_entry.set_text(&cfg.default_port.to_string());
        self.allow_locked_check
            .set_active(cfg.allow_desktop_when_locked);

        self.refresh_interfaces(cfg.default_port);
    }

    pub fn refresh_interfaces(&self, port: u16) {
        while let Some(child) = self.iface_list_box.first_child() {
            self.iface_list_box.remove(&child);
        }

        let Ok(ifaces) = discover_network_interfaces() else {
            let empty = gtk4::Label::new(Some("Unable to query local network interfaces."));
            empty.add_css_class("mr-muted");
            empty.set_xalign(0.0);
            self.iface_list_box.append(&empty);
            return;
        };

        let mut entries: Vec<(u8, String, String, String)> = Vec::new();
        for iface in ifaces {
            if matches!(iface.kind, InterfaceKind::Loopback) {
                continue;
            }
            let lc = iface.name.to_ascii_lowercase();
            let is_container_bridge = [
                "docker",
                "lxcbr",
                "pterodactyl",
                "virbr",
                "veth",
                "br-",
                "vmnet",
                "vboxnet",
                "dummy",
            ]
            .iter()
            .any(|pfx| lc.starts_with(pfx));
            if is_container_bridge {
                continue;
            }

            let rank = if matches!(iface.kind, InterfaceKind::VpnOverlay) {
                0u8
            } else if ["wl", "en", "eth"].iter().any(|pfx| lc.starts_with(pfx)) {
                1u8
            } else {
                2u8
            };
            let kind_label = if matches!(iface.kind, InterfaceKind::VpnOverlay) {
                "Tailscale / VPN"
            } else if lc.starts_with("wl") {
                "Wi-Fi"
            } else if lc.starts_with("en") || lc.starts_with("eth") {
                "Ethernet"
            } else {
                "LAN"
            };

            for ip in iface.addrs {
                if !ip.is_ipv4() {
                    continue;
                }
                entries.push((
                    rank,
                    iface.name.clone(),
                    kind_label.to_string(),
                    format!("{ip}:{port}"),
                ));
            }
        }
        entries.sort_by(|a, b| a.0.cmp(&b.0).then_with(|| a.1.cmp(&b.1)));

        let mut shown = 0usize;
        for (_, _ifname, kind_label, endpoint) in entries.into_iter().take(3) {
            let row = gtk4::Box::new(gtk4::Orientation::Horizontal, 8);
            row.add_css_class("mr-subrow");

            let kind_chip = gtk4::Label::new(Some(&kind_label));
            kind_chip.add_css_class("mr-perm-chip");

            let addr_lbl = gtk4::Label::new(Some(&endpoint));
            addr_lbl.add_css_class("mr-mono");
            addr_lbl.set_xalign(0.0);
            addr_lbl.set_hexpand(true);
            addr_lbl.set_ellipsize(gtk4::pango::EllipsizeMode::End);

            let copy_btn = gtk4::Button::with_label("Copy IP");
            copy_btn.add_css_class("mr-btn-ghost");
            let ep_copy = endpoint.clone();
            let fb = self.action_feedback_label.clone();
            copy_btn.connect_clicked(move |btn| {
                WidgetExt::display(btn).clipboard().set_text(&ep_copy);
                fb.set_text(&format!("Copied endpoint {ep_copy} to clipboard."));
            });

            row.append(&kind_chip);
            row.append(&addr_lbl);
            row.append(&copy_btn);
            self.iface_list_box.append(&row);
            shown += 1;
        }

        if shown == 0 {
            let empty = gtk4::Label::new(Some(
                "No LAN or Tailscale IPv4 address active yet. Connect Wi-Fi or Tailscale.",
            ));
            empty.add_css_class("mr-muted");
            empty.set_xalign(0.0);
            empty.set_wrap(true);
            empty.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
            self.iface_list_box.append(&empty);
        }
    }

    pub fn set_paired_devices(&self, devices: &[DeviceSummary]) {
        while let Some(child) = self.paired_list_box.first_child() {
            self.paired_list_box.remove(&child);
        }

        let active_devices: Vec<&DeviceSummary> =
            devices.iter().filter(|d| !d.record.revoked).collect();
        self.paired_count_label.set_text(&format!(
            "{} active {}",
            active_devices.len(),
            if active_devices.len() == 1 {
                "device"
            } else {
                "devices"
            }
        ));

        if active_devices.is_empty() {
            let empty = gtk4::Label::new(Some(
                "No paired devices yet. Generate a code above and enter it on your Android phone or remote client.",
            ));
            empty.add_css_class("mr-muted");
            empty.set_xalign(0.0);
            empty.set_wrap(true);
            empty.set_wrap_mode(gtk4::pango::WrapMode::WordChar);
            self.paired_list_box.append(&empty);
            return;
        }

        for item in active_devices {
            let row = gtk4::Box::new(gtk4::Orientation::Horizontal, 10);
            row.add_css_class("mr-subrow");

            let badge = gtk4::CenterBox::new();
            badge.add_css_class("mr-icon-badge");
            badge.set_size_request(36, 36);
            badge.set_valign(gtk4::Align::Center);
            let icon = gtk4::Image::from_icon_name("computer-symbolic");
            icon.set_pixel_size(18);
            badge.set_center_widget(Some(&icon));

            let info_col = gtk4::Box::new(gtk4::Orientation::Vertical, 2);
            info_col.set_hexpand(true);
            info_col.set_valign(gtk4::Align::Center);

            let title = gtk4::Label::new(Some(&item.record.name));
            title.add_css_class("mr-row-title");
            title.set_xalign(0.0);
            title.set_ellipsize(gtk4::pango::EllipsizeMode::End);

            let last_ip = item
                .record
                .last_addresses
                .first()
                .map(String::as_str)
                .unwrap_or("paired client");
            let sub = gtk4::Label::new(Some(&format!("{} | {}", item.record.device_id, last_ip)));
            sub.add_css_class("mr-row-sub");
            sub.set_xalign(0.0);
            sub.set_ellipsize(gtk4::pango::EllipsizeMode::Middle);

            info_col.append(&title);
            info_col.append(&sub);

            let mask = PermissionsMask::from_bits_truncate(item.permissions_bits);
            let full_access = mask.contains(PermissionsMask::DESKTOP_VIEW)
                && mask.contains(PermissionsMask::DESKTOP_INPUT)
                && mask.contains(PermissionsMask::SHELL);

            let perm_chip = gtk4::Label::new(Some(if full_access {
                "Full Access"
            } else {
                "Shell Only"
            }));
            perm_chip.add_css_class("mr-perm-chip");

            let toggle_btn = gtk4::Button::with_label("Toggle Access");
            toggle_btn.add_css_class("mr-btn-ghost");
            let next_bits = if full_access {
                PermissionsMask::SHELL.bits()
            } else {
                PermissionsMask::all().bits()
            };
            let did_perm = item.record.device_id.clone();
            let cb_perm = Rc::clone(&self.on_toggle_perm);
            toggle_btn.connect_clicked(move |_| {
                if let Some(f) = cb_perm.borrow().as_ref() {
                    f(did_perm.clone(), next_bits);
                }
            });

            let rev_btn = gtk4::Button::with_label("Revoke");
            rev_btn.add_css_class("mr-btn-danger");
            let did_rev = item.record.device_id.clone();
            let cb_rev = Rc::clone(&self.on_revoke);
            rev_btn.connect_clicked(move |_| {
                if let Some(f) = cb_rev.borrow().as_ref() {
                    f(did_rev.clone());
                }
            });

            row.append(&badge);
            row.append(&info_col);
            row.append(&perm_chip);
            row.append(&toggle_btn);
            row.append(&rev_btn);
            self.paired_list_box.append(&row);
        }
    }
}

impl Default for HostView {
    fn default() -> Self {
        Self::new()
    }
}
