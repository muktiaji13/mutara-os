use gtk4::prelude::*;
use gtk4::Application;
use mutara_pterodactyl::services::{collect_live_snapshot, format_megabytes};
use mutara_pterodactyl::ui::{build_ui, load_and_validate_css};

fn print_cli_status() {
    let snap = collect_live_snapshot();
    println!(
        "Mutara Pterodactyl Local Stack - Total RAM: {}",
        format_megabytes(snap.total_ram_bytes())
    );
    println!(
        "\nPterodactyl Panel [{}] ({}) - http://localhost:8000",
        if snap.panel_online {
            "ONLINE"
        } else {
            "STOPPED"
        },
        format_megabytes(snap.panel_ram_bytes)
    );
    for u in &snap.panel_units {
        println!(
            "  - {:<26} {:<10} {}",
            u.label,
            u.state_text,
            format_megabytes(u.memory_bytes)
        );
    }

    println!(
        "\nWings & Docker Node [{}] ({}) - localhost:8080",
        if snap.wings_online {
            "ONLINE"
        } else {
            "STOPPED"
        },
        format_megabytes(snap.wings_ram_bytes)
    );
    for u in &snap.wings_units {
        println!(
            "  - {:<26} {:<10} {}",
            u.label,
            u.state_text,
            format_megabytes(u.memory_bytes)
        );
    }
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.iter().any(|a| a == "--status") {
        print_cli_status();
        return;
    }

    if std::env::var_os("GSK_RENDERER").is_none() {
        std::env::set_var("GSK_RENDERER", "cairo");
    }

    if args.iter().any(|a| a == "--check-css") {
        if let Err(err) = gtk4::init() {
            eprintln!("GTK4 init failed: {}", err);
            std::process::exit(1);
        }
        match load_and_validate_css(false) {
            Ok(()) => {
                println!("GTK4_CSS_OK");
                return;
            }
            Err(errs) => {
                for e in errs {
                    eprintln!("GTK4 CSS error: {}", e);
                }
                std::process::exit(1);
            }
        }
    }

    let app = Application::builder()
        .application_id("org.mutara.Pterodactyl")
        .build();
    app.connect_activate(build_ui);
    app.run();
}
