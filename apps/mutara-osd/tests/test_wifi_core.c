/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/wifi_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_toggle_labels_and_radio_parse(void) {
    assert(strcmp(mutara_wifi_toggle_button_label(true), "Disable Wi-Fi") == 0);
    assert(strcmp(mutara_wifi_toggle_button_label(false), "Enable Wi-Fi") == 0);

    bool en = false;
    assert(mutara_wifi_parse_radio("enabled\n", &en) && en == true);
    assert(mutara_wifi_parse_radio("disabled\n", &en) && en == false);
    assert(!mutara_wifi_parse_radio("bogus", &en));
}

static void test_device_filter_hides_container_bridges_and_detects_vpn(void) {
    assert(mutara_wifi_is_ignored_interface("lo", "loopback"));
    assert(mutara_wifi_is_ignored_interface("docker0", "bridge"));
    assert(mutara_wifi_is_ignored_interface("pterodactyl0", "bridge"));
    assert(mutara_wifi_is_ignored_interface("lxcbr0", "bridge"));
    assert(mutara_wifi_is_ignored_interface("veth8a91bc", "ethernet"));
    assert(mutara_wifi_is_ignored_interface("br-9c12aa", "bridge"));
    assert(mutara_wifi_is_ignored_interface("virbr0", "bridge"));
    assert(mutara_wifi_is_ignored_interface("vh0", "ethernet"));
    assert(!mutara_wifi_is_ignored_interface("wlan0", "wifi"));
    assert(!mutara_wifi_is_ignored_interface("enp2s0", "ethernet"));
    assert(!mutara_wifi_is_ignored_interface("tailscale0", "tun"));

    const char *raw_devs =
        "wlan0:wifi:connected:Bamboe_Range\n"
        "tailscale0:tun:connected (externally):tailscale0\n"
        "pterodactyl0:bridge:connected (externally):pterodactyl0\n"
        "docker0:bridge:connected (externally):docker0\n"
        "lxcbr0:bridge:connected (externally):lxcbr0\n"
        "wan0:wireguard:connected (externally):wan0\n"
        "vh0:ethernet:unmanaged:\n"
        "lo:loopback:unmanaged:\n";

    MutaraNetDeviceSummary sum;
    int rc = mutara_wifi_parse_devices(raw_devs, &sum);
    assert(rc > 0);
    assert(sum.has_wifi_device);
    assert(strcmp(sum.wifi_device, "wlan0") == 0);
    assert(sum.wifi_connected);
    assert(strcmp(sum.active_ssid, "Bamboe_Range") == 0);
    assert(!sum.ethernet_connected);
    assert(sum.vpn_active);
    assert(strcmp(sum.vpn_name, "tailscale0") == 0);
}

static void test_scan_list_unescaping_dedup_and_sorting(void) {
    const char *raw_saved =
        "Bamboe_Range:802-11-wireless\n"
        "Home\\:Office:802-11-wireless\n"
        "Wired connection 1:802-3-ethernet\n"
        "docker0:bridge\n";

    char saved_ssids[16][128];
    int saved_cnt = mutara_wifi_parse_saved_connections(raw_saved, saved_ssids, 16);
    assert(saved_cnt == 2);
    assert(strcmp(saved_ssids[0], "Bamboe_Range") == 0);
    assert(strcmp(saved_ssids[1], "Home:Office") == 0);

    const char *saved_ptrs[2] = {saved_ssids[0], saved_ssids[1]};
    const char *raw_scan =
        " :Neighbor_2G:WPA2:52\n"
        "*:Cafe\\:5G\\\\Guest:WPA2 WPA3:84\n"
        " :   :WPA2:70\n"
        " ::WPA2:90\n"
        " :Neighbor_2G:WPA2:88\n"
        " :Open_Lobby::65\n"
        " :Home\\:Office:WPA2:74\n";

    MutaraWifiAp aps[16];
    int ap_cnt = mutara_wifi_parse_scan_list(raw_scan, saved_ptrs, saved_cnt, aps, 16);
    assert(ap_cnt == 4);

    /* Active in-use AP must be sorted first */
    assert(aps[0].in_use);
    assert(strcmp(aps[0].ssid, "Cafe:5G\\Guest") == 0);
    assert(aps[0].secured);
    assert(aps[0].signal == 84);
    assert(!aps[0].is_saved);

    /* Next strongest deduplicated AP (88 beats 52) */
    assert(!aps[1].in_use);
    assert(strcmp(aps[1].ssid, "Neighbor_2G") == 0);
    assert(aps[1].signal == 88);
    assert(aps[1].secured);

    /* Saved network */
    assert(strcmp(aps[2].ssid, "Home:Office") == 0);
    assert(aps[2].signal == 74);
    assert(aps[2].is_saved);
    assert(aps[2].secured);

    /* Open network */
    assert(strcmp(aps[3].ssid, "Open_Lobby") == 0);
    assert(aps[3].signal == 65);
    assert(!aps[3].secured);
}

int main(void) {
    test_toggle_labels_and_radio_parse();
    test_device_filter_hides_container_bridges_and_detects_vpn();
    test_scan_list_unescaping_dedup_and_sorting();
    printf("ALL MUTARA-OSD WIFI CORE TESTS PASSED.\n");
    return 0;
}
