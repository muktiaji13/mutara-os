<?php
declare(strict_types=1);

/**
 * Idempotent Local Bootstrap for MutaraOS Pterodactyl Panel + Wings:
 * - Upserts admin user: mukti / mukti@mutara.local / password: mutara (or MUTARA_PTERO_ADMIN_PASS)
 * - Upserts Location: mutara.local ("Mutara Local")
 * - Upserts Node: Mutara Local Node (http://localhost:8080, SFTP :2022)
 * - Upserts local port allocations on 127.0.0.1 (25565..25569, 3000..3004, 8100..8104)
 * - Exports synchronized /etc/pterodactyl/config.yml (0600) & /etc/mutara/pterodactyl-local.json (0644)
 */

$panelDir = '/var/www/pterodactyl';
require $panelDir . '/vendor/autoload.php';
$app = require $panelDir . '/bootstrap/app.php';
$kernel = $app->make(\Illuminate\Contracts\Console\Kernel::class);
$kernel->bootstrap();

use Illuminate\Contracts\Hashing\Hasher;
use Pterodactyl\Models\Allocation;
use Pterodactyl\Models\Location;
use Pterodactyl\Models\Node;
use Pterodactyl\Models\User;
use Pterodactyl\Services\Nodes\NodeCreationService;
use Pterodactyl\Services\Users\UserCreationService;
use Symfony\Component\Yaml\Yaml;

// 1. Admin User (idempotent upsert)
$adminEmail = 'mukti@mutara.local';
$adminUser  = 'mukti';
$adminPass  = getenv('MUTARA_PTERO_ADMIN_PASS') ?: 'mutara';

$user = User::query()
    ->where('email', $adminEmail)
    ->orWhere('username', $adminUser)
    ->first();

if ($user === null) {
    /** @var UserCreationService $userCreator */
    $userCreator = $app->make(UserCreationService::class);
    $user = $userCreator->handle([
        'email'      => $adminEmail,
        'username'   => $adminUser,
        'name_first' => 'Mukti',
        'name_last'  => 'Admin',
        'password'   => $adminPass,
        'root_admin' => true,
    ]);
    echo "[bootstrap] Created admin user '{$user->username}' ({$user->email}).\n";
} else {
    /** @var Hasher $hasher */
    $hasher = $app->make(Hasher::class);
    $user->email      = $adminEmail;
    $user->username   = $adminUser;
    $user->password   = $hasher->make($adminPass);
    $user->root_admin = true;
    $user->save();
    echo "[bootstrap] Verified/updated existing admin user '{$user->username}'.\n";
}

// 2. Local Location
$location = Location::query()->firstOrCreate(
    ['short' => 'mutara.local'],
    ['long' => 'Mutara Local Workstation']
);

// 3. Local Node
$nodeName = 'Mutara Local Node';
$node = Node::query()->where('name', $nodeName)->first();

$nodeAttrs = [
    'name'                => $nodeName,
    'description'         => 'Local MutaraOS Docker & Wings Node',
    'location_id'         => $location->id,
    'fqdn'                => 'localhost',
    'scheme'              => 'http',
    'behind_proxy'        => false,
    'public'              => true,
    'maintenance_mode'    => false,
    'memory'              => 4096,
    'memory_overallocate' => 0,
    'disk'                => 40960,
    'disk_overallocate'   => 0,
    'upload_size'         => 100,
    'daemonListen'        => 8080,
    'daemonSFTP'          => 2022,
    'daemonBase'          => '/var/lib/pterodactyl/volumes',
];

if ($node === null) {
    /** @var NodeCreationService $nodeCreator */
    $nodeCreator = $app->make(NodeCreationService::class);
    $node = $nodeCreator->handle($nodeAttrs);
    echo "[bootstrap] Created node '{$node->name}' (uuid={$node->uuid}).\n";
} else {
    $node->forceFill($nodeAttrs)->save();
    echo "[bootstrap] Verified/updated existing node '{$node->name}' (uuid={$node->uuid}).\n";
}

// 4. Seed Local Allocations
$ports = array_merge(range(25565, 25569), range(3000, 3004), range(8100, 8104));
$addedPorts = 0;
foreach ($ports as $port) {
    $alloc = Allocation::query()->firstOrCreate(
        [
            'node_id' => $node->id,
            'ip'      => '127.0.0.1',
            'port'    => $port,
        ],
        [
            'ip_alias' => 'localhost',
        ]
    );
    if ($alloc->wasRecentlyCreated) {
        $addedPorts++;
    }
}
echo "[bootstrap] Allocations ready (" . count($ports) . " total, {$addedPorts} newly created).\n";

// 5. Generate /etc/pterodactyl/config.yml synchronized with Node UUID & decrypted daemon token
if (is_dir('/etc/pterodactyl') || mkdir('/etc/pterodactyl', 0755, true)) {
    $cfg = $node->getConfiguration();
    $cfg['debug'] = false;
    $cfg['api']['host'] = '127.0.0.1';
    $cfg['api']['port'] = 8080;
    $cfg['api']['ssl']['enabled'] = false;
    $cfg['system']['data'] = '/var/lib/pterodactyl/volumes';
    $cfg['system']['sftp']['bind_address'] = '127.0.0.1';
    $cfg['system']['sftp']['bind_port'] = 2022;
    $cfg['remote'] = 'http://127.0.0.1:8000';
    $cfg['allowed_origins'] = [
        'http://localhost:8000',
        'http://127.0.0.1:8000',
    ];

    $yamlFlags = defined(Yaml::class . '::DUMP_EMPTY_ARRAY_AS_SEQUENCE')
        ? Yaml::DUMP_EMPTY_ARRAY_AS_SEQUENCE
        : 0;
    $yaml = Yaml::dump($cfg, 6, 2, $yamlFlags);
    $cfgPath = '/etc/pterodactyl/config.yml';
    if (is_writable('/etc/pterodactyl') || is_writable($cfgPath)) {
        file_put_contents($cfgPath, $yaml);
        @chmod($cfgPath, 0600);
        echo "[bootstrap] Wrote synchronized Wings config to {$cfgPath}.\n";
    }
}

// 6. Non-secret metadata file for GUI/CLI display
if (is_dir('/etc/mutara') || @mkdir('/etc/mutara', 0755, true)) {
    $metaPath = '/etc/mutara/pterodactyl-local.json';
    if (is_writable('/etc/mutara') || is_writable($metaPath)) {
        $meta = [
            'panel_url'   => 'http://localhost:8000',
            'wings_url'   => 'http://localhost:8080',
            'sftp_port'   => 2022,
            'admin_user'  => $adminUser,
            'admin_email' => $adminEmail,
            'node_name'   => $node->name,
            'node_uuid'   => $node->uuid,
        ];
        file_put_contents($metaPath, json_encode($meta, JSON_PRETTY_PRINT | JSON_UNESCAPED_SLASHES) . "\n");
        @chmod($metaPath, 0644);
    }
}
