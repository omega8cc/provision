<?php
$script_user = d('@server_master')->script_user;
if (!$script_user) {
  $script_user = drush_get_option('script_user');
}
if (!$script_user && $server->script_user) {
  $script_user = $server->script_user;
}

$aegir_root = d('@server_master')->aegir_root;
if (!$aegir_root) {
  $aegir_root = drush_get_option('aegir_root');
}
if (!$aegir_root && $server->aegir_root) {
  $aegir_root = $server->aegir_root;
}

$nginx_config_mode = d('@server_master')->nginx_config_mode;
if (!$nginx_config_mode) {
  $nginx_config_mode = drush_get_option('nginx_config_mode');
}
if (!$nginx_config_mode && $server->nginx_config_mode) {
  $nginx_config_mode = $server->nginx_config_mode;
}

$phpfpm_mode = d('@server_master')->phpfpm_mode;
if (!$phpfpm_mode) {
  $phpfpm_mode = drush_get_option('phpfpm_mode');
}
if (!$phpfpm_mode && $server->phpfpm_mode) {
  $phpfpm_mode = $server->phpfpm_mode;
}

// We can use $server here once we have proper inheritance.
// See Provision_Service_http_nginx_ssl for details.
$phpfpm_socket_path = Provision_Service_http_nginx::getPhpFpmSocketPath();

$nginx_is_modern = d('@server_master')->nginx_is_modern;
if (!$nginx_is_modern) {
  $nginx_is_modern = drush_get_option('nginx_is_modern');
}
if (!$nginx_is_modern && $server->nginx_is_modern) {
  $nginx_is_modern = $server->nginx_is_modern;
}

$nginx_has_etag = d('@server_master')->nginx_has_etag;
if (!$nginx_has_etag) {
  $nginx_has_etag = drush_get_option('nginx_has_etag');
}
if (!$nginx_has_etag && $server->nginx_has_etag) {
  $nginx_has_etag = $server->nginx_has_etag;
}

$nginx_has_http2 = d('@server_master')->nginx_has_http2;
if (!$nginx_has_http2) {
  $nginx_has_http2 = drush_get_option('nginx_has_http2');
}
if (!$nginx_has_http2 && $server->nginx_has_http2) {
  $nginx_has_http2 = $server->nginx_has_http2;
}

$nginx_has_http3 = d('@server_master')->nginx_has_http3;
if (!$nginx_has_http3) {
  $nginx_has_http3 = drush_get_option('nginx_has_http3');
}
if (!$nginx_has_http3 && $server->nginx_has_http3) {
  $nginx_has_http3 = $server->nginx_has_http3;
}

$nginx_has_ktls = d('@server_master')->nginx_has_ktls;
if (!$nginx_has_ktls) {
  $nginx_has_ktls = drush_get_option('nginx_has_ktls');
}
if (!$nginx_has_ktls && $server->nginx_has_ktls) {
  $nginx_has_ktls = $server->nginx_has_ktls;
}

$nginx_has_gzip = d('@server_master')->nginx_has_gzip;
if (!$nginx_has_gzip) {
  $nginx_has_gzip = drush_get_option('nginx_has_gzip');
}
if (!$nginx_has_gzip && $server->nginx_has_gzip) {
  $nginx_has_gzip = $server->nginx_has_gzip;
}

$satellite_mode = d('@server_master')->satellite_mode;
if (!$satellite_mode) {
  $satellite_mode = drush_get_option('satellite_mode');
}
if (!$satellite_mode && $server->satellite_mode) {
  $satellite_mode = $server->satellite_mode;
}
?>

###
### The site's database credentials as variables. Declared empty here and
### set by the vhost right after this include (set directives apply in
### textual order), for the locations below that declare their own
### fastcgi_param set: nginx inherits the server level params only into a
### location that declares none, so those requests reached PHP without the
### db_* params, and the cloaked settings.php then defined no database.
###
set $boa_db_type "";
set $boa_db_name "";
set $boa_db_user "";
set $boa_db_passwd "";
set $boa_db_host "";
set $boa_db_port "";
set $boa_db_creds_urlencoded "";
#######################################################
###  nginx.conf site level extended vhost include start
#######################################################

###
### Use the main site name if available, instead of
### potentially virtual server_name when alias is set
### as redirection target. See #2358977 for details.
###
if ($main_site_name = '') {
  set $main_site_name "$server_name";
}

###
### The scheme every redirect below keeps. A site without its own
### certificate is served over HTTPS by the box's wildcard SSL front, which
### reaches this vhost over plain HTTP and says so in X-Forwarded-Proto, so
### $scheme alone would send that visitor to http://. Same trust as the
### base_url logic in global.inc: a client sending the header on port 80
### changes only the redirects it is served itself.
###
set $boa_visitor_scheme $scheme;
if ($http_x_forwarded_proto = "https") {
  set $boa_visitor_scheme "https";
}

###
### Guards next to each other that end in the same return share one if: nginx
### keeps a location context for every if and every location of this file in
### every server block that includes it, about 6 KB each. The set joins the
### variables with ':' in the order the separate ifs read them, and the
### pattern is true when any part is neither empty nor "0", the test an if
### makes of one variable. So every joined variable takes values without ':'
### (0 or 1, empty or a word); one that can hold any text comes last, after
### a part that cannot hold ':'. The patterns have no capturing groups.
###

###
### Block “node-chain” URL mutation spam.
### Examples:
### /node/1771/pl/node/1771/es/node/1771/...
### /pl/node/1771/es/node/1771/...
###
### Block “language-prefix chain” URL mutation spam.
### Examples (4+ language-like prefixes in a row):
### /pl/en/fr/de/office/city-benelux
### /pt-br/es/it/nl/product/ai-driven-project-manager
### /zh-hans/ja/ko/en/node/1771
### /en/en/en/en/anything
###
set $boa_fold "$is_node_chain:$is_lang_chain";
if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
  return 404;
}

###
### Block static-asset “chain” URL mutation spam (see the $is_static_chain map
### in server.tpl.php).  444 here, before the /(?:external|system)/ asset router
### (~942) routes the absent file to @drupal -> /index.php -> php-fpm.  Uses 444
### (drop, no response) to match the hostile-traffic family and feed the per-IP
### 444 counter, vs the 404 used by the node/lang-chain siblings above.
###
if ($is_static_chain) {
  return 444;
}

###
### Block the content-path twin of the static-asset chain flood (see the
### $is_content_chain composed map in server.tpl.php).  404 (cheap, no php-fpm)
### matching the node/lang-chain content-shape siblings rather than 444 — these
### are content URLs, so a recoverable 404 keeps the false-positive blast radius
### small.  Converts the served-200 variant into a no-bootstrap 404.
###
<?php
// The $is_amp_chain map is declared in the BOA-written http-scope file, NOT in
// the master render, and this guard renders only when that file declares it:
// no delivery order can reference an undefined variable, which matters because
// that is a whole-box nginx [emerg] and the upgrade path restarts nginx without
// a configtest.  Read the file once here; the later gates in this template
// reuse the same body.  An absent or unreadable file yields '', so every gate
// is simply FALSE.
$boa_zones_file = '/etc/nginx/conf.d/limit-req-zones-boa.conf';
$boa_zones_body = @is_file($boa_zones_file)
  ? (string) @file_get_contents($boa_zones_file)
  : '';
$boa_amp_chain = (strpos($boa_zones_body, 'map $args $is_amp_chain') !== FALSE);
// BOA's own scheduled cron call to a Drupal 9.5+ site may run in the account's
// cron-only pool (two workers, 540 s): the Drupal 8+ cron location below then
// passes to $boa_cron_socket, a map of the same file that names the request's
// own pool unless root's fragment for the account sends that call to the cron
// pool. Without the map it passes to the request's own pool, as before.
$boa_cron_pool_map = (strpos($boa_zones_body, 'map "$http_x_boa_cron_long|$boa_cron_route|$boa_cron_pool" $boa_cron_socket {') !== FALSE);
// The country part of the Speed Booster cache key.  Its map is declared in
// the same file and gives an empty value for every vhost the operator has
// not opted in, so the keys below name it only when that file declares it
// and stay what they were everywhere else.
$boa_geo_key_part = (strpos($boa_zones_body, 'map $boa_geo_vary $boa_geo_key {') !== FALSE)
  ? '$boa_geo_key'
  : '';
if ($boa_amp_chain):
?>
###
### Block HTML-entity "amp chain" query mutation spam (see the $is_amp_chain
### map in the BOA http-scope zones file).  404 (cheap, no php-fpm) like the
### node/lang/content-chain siblings: the URL is a real content page carrying
### a broken query, so a recoverable 404 keeps the blast radius small and
### tells crawlers to drop the URL.
###
<?php endif; ?>
###
### Block the Referer-less /print* flood (see $is_print_path /
### $block_print_no_referer in server.tpl.php).  404, not 444: search crawlers
### never send a Referer, so this class also contains Googlebot/Bingbot hits on
### linked print pages — a 444 reached them as Cloudflare 520 / proxy 502 and
### produced GSC "Server error (5xx)" churn plus wasted crawl-budget retries.
### A static 404 is equally php-fpm-free, still starves the botnet, and is the
### right crawl outcome anyway (print pages are duplicate content that should
### not be indexed); mirrors the $is_content_chain guard above.  A legitimate
### print or email-this-page click carries a Referer and passes straight
### through.  Works regardless of whether any print module is enabled, on D7
### and D10+.
###
### Block the Referer-less Flag-module toggle flood (see $is_flag_toggle /
### $block_flag_no_referer in server.tpl.php).  404, not 444, for the same
### crawler-safety reasons as the /print* guard above: the no-Referer class
### includes crawlers following flag action links, and a static 404 is
### php-fpm-free, starves the botnet, and tells crawlers to drop the URL.
### A real flag click carries a Referer (and a valid session token) and
### passes straight through; POST-based flagging is untouched (the composed
### map is GET-only).  Works regardless of whether the Flag module is
### enabled, on D7 and D8+.
###
### Block the cold HybridAuth window flood (see $is_hybridauth_window /
### $block_hybridauth_no_referer in server.tpl.php).  404, not 444, for the
### same crawler-safety reasons as the guards above: a static 404 is
### php-fpm-free, starves the botnet, and tells crawlers to drop the URL.
### Fires only on the intersection of no Referer AND no session cookie, so
### BOTH hops of a real login pass: the initiating click carries a Referer,
### and the provider's return hop — which lands back on this same window path
### as hauth_return_to, often Referer-less — carries the session cookie the
### outbound leg created.  /hybridauth/endpoint is the provider's callback
### target and stays unguarded.  Works regardless of whether the HybridAuth
### module is enabled.
###
set $boa_fold "$is_content_chain<?php if ($boa_amp_chain): ?>:$is_amp_chain<?php endif; ?>:$block_print_no_referer:$block_flag_no_referer:$block_hybridauth_no_referer";
if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
  return 404;
}

###
### Mitigation for https://www.drupal.org/SA-CORE-2018-002
###
set $rce "ZZ";
if ( $query_string ~* (23value|23default_value|element_parents=%23) ) {
  set $rce "A";
}
if ( $request_method = POST ) {
  set $rce "${rce}B";
}
if ( $rce = "AB" ) {
  return 444;
}

set $nocache_details "Cache";

###
### Drop security-banned client IPs (populated by the BOA monitor/firewall
### layer).  Keyed on $remote_addr, which Cloudflare realip resolves to the
### real client, so the ban bites CF-proxied traffic, not only direct.
###
if ($is_banned) {
  return 444;
}

<?php
// The $boa_fleet_* maps are declared in the BOA-written http-scope zones file,
// under the same render-gate contract as the amp-chain guard above, whose read
// of that file is reused here; the fallback read runs only if that gate ever
// moves below this one.
if (!isset($boa_zones_body)) {
  $boa_zones_file = '/etc/nginx/conf.d/limit-req-zones-boa.conf';
  $boa_zones_body = @is_file($boa_zones_file)
    ? (string) @file_get_contents($boa_zones_file)
    : '';
}
if (strpos($boa_zones_body, 'map $boa_fleet_uaid $boa_fleet_block {') !== FALSE):
?>
###
### Refuse a declared distributed-crawler fleet fingerprint (see the
### $boa_fleet_* maps in the BOA http-scope zones file).  429 because no IDS
### scorer counts it; the maps exempt Referer-bearing and logged-in requests
### for every non-crawler agent.  After the ban guard, so a banned address
### still gets its 444.
###
if ($boa_fleet_block) {
  return 429;
}
<?php endif; ?>

###
### Return 404 on special PHP URLs to avoid revealing version used,
### even indirectly. See also: https://drupal.org/node/2116387
###
if ( $args ~* "=PHP[A-Z0-9]{8}-" ) {
  return 404;
}

###
### Deny probes for secret/config paths (never valid on a hosted site, any UA).
###
### Deny foreign-CMS admin probes (WordPress/Joomla/phpMyAdmin path tokens that
### cannot exist on a Drupal/Backdrop/Hostmaster docroot — see $is_cms_probe in
### server.tpl.php).  444 drops them before the extensionless variant routes to
### @drupal -> /index.php -> php-fpm, removing the bootstrap-per-probe FPM sink
### and feeding the scan_nginx 444 counter.  Whole-segment match only; generic
### auth words are left to the IDS aggregate detector, not blocked here.
###
### Deny forged AI user-agents.  Google-Extended / Applebot-Extended are
### robots.txt-only tokens a real client never sends — proof of forgery.
###
set $boa_fold "$is_secret_path:$is_cms_probe:$is_ai_forged";
if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
  return 444;
}

###
### Deny AI training / bulk-collection crawlers by default.  A per-site BOA
### opt-in (the ai_policy fragment) sets $ai_train_allow 1 to exempt a site;
### $ai_train_allow is defaulted to 0 before the ai_policy include in the vhost
### template, so without a fragment training stays blocked.  ($is_ai_search /
### $is_ai_user / $is_ai_utility per-site BLOCK is carried directly by the
### fragment as `if ($is_ai_*) { return 444; }`, so no global guard for them.)
###
set $ai_train_block $is_ai_training;
if ($ai_train_allow) {
  set $ai_train_block '';
}
if ($ai_train_block) {
  return 444;
}

###
### Deny EVASIVE AI user-fetchers (Perplexity-User) by default.  Same shape as
### training: they identify as user-triggered but ignore robots.txt and, when
### blocked, drop their UA and rotate IPs/ASNs, so this UA block is best-effort
### and the IDS/csf layer is the real backstop.  A per-site opt-in sets
### $ai_evasive_allow 1 (defaulted to 0 before the ai_policy include in the
### vhost template) to exempt a site.
###
set $ai_evasive_block $is_ai_evasive;
if ($ai_evasive_allow) {
  set $ai_evasive_block '';
}

###
### Deny crawlers.
###
### Block semalt botnet.
###
set $boa_fold "$ai_evasive_block:$is_crawler:$is_botnet";
if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
  return 444;
}

###
### Include high load protection config if exists.
###
include /data/conf/nginx_high_load.con[f];

###
### Deny not compatible request methods without 405 response. A method holds
### only A-Z, '_' and '-' (nginx refuses any other byte in HTTP/1, 2 and 3),
### so the first part is matched whole and the truth test starts after it.
###
### Deny listed requests for security reasons.
###
### Deny false UA/bots trying known security patterns.
###
### Detect TLS ClientHello sent to a plain HTTP port.
###
set $boa_fold "$request_method:$is_denied:$ua_denied:$tls_on_plain";
if ( $boa_fold ~ "^(?!(?:GET|HEAD|POST|PUT|PATCH|DELETE|OPTIONS):)|:(?:[^0:]|0[^:])" ) {
  return 444;
}

###
### The Drupal and Backdrop installer is never served (SA-CORE-2026-017 is
### the reason to be strict). The last location of this file answers 404 to
### every .php it does not name, but the local include files below are read
### before it and nginx takes regex locations in the order it reads them, so
### a PHP location added there would reach install.php. Tested here, at
### server level and above those includes, where no location can take the
### request first. No capturing group in the pattern.
###
if ( $uri ~* "^/(?:core/)?install\.php(?:/|$)" ) {
  return 404;
}

###
### Add recommended HTTP headers
### Note: any location with its own add_header directives cancels ALL
### inherited add_header lines, so this pair is re-stated verbatim in
### every such static-serving location below. Do not deduplicate.
###
add_header X-Content-Type-Options "nosniff";
add_header X-Frame-Options "SAMEORIGIN" always;

<?php if ($nginx_has_http3): ?>
###
### Add recommended HTTP/3 headers
### https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Alt-Svc
###
add_header Alt-Svc 'h3=":443"; ma=86400';
<?php endif; ?>

###
### Force clean URLs for Drupal 8+.
###
rewrite ^/index.php/(.*)$ $boa_visitor_scheme://$host/$1 permanent;

###
### Include high level local configuration override if exists.
###
include  <?php print $aegir_root; ?>/config/server_master/nginx/post.d/nginx_force_include*;

###
### Include PHP-FPM version override logic if exists.
###
include  <?php print $aegir_root; ?>/config/server_master/nginx/post.d/fpm_include*;

###
### Allow to use non-default PHP-FPM version for the site
### listed in the special include file.
###
if ($user_socket = '') {
  set $user_socket "<?php print $script_user; ?>";
}

###
### Allow access to site-specific well-known/mta-sts.txt file.
### Example:
###   static/control/mta-sts-sitename.com.txt
###   static/control/mta-sts-otherone.com.txt
###
location ^~ /.well-known/mta-sts.txt {
  allow all;
  alias <?php print $aegir_root; ?>/static/control/mta-sts-$main_site_name.txt;
  try_files $uri 404;
}

###
### HTTPRL standard support. The prefix carries the directives itself: a
### nested regex location repeating the prefix took every URI it takes, and
### cost a location context more.
###
location ^~ /httprl_async_function_callback {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### HTTPRL test mode support: logged-in users only, no bots. The checks sit
### in the location that serves the path: beside a nested location they
### never ran, since nginx runs only the chosen location's own checks.
###
location ^~ /admin/httprl-test {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

<?php
// D7 background_process/background_batch drive batches via self-HTTP POSTs
// to /bgp-start/<handle>/<token>; under FPM saturation the re-dispatch loop
// feeds itself into a request wall the edge cannot ban (the source is the
// box's own address). The per-vhost bgp_flood cap bounds that wall while
// clearing worst-case legitimate cadence with headroom.
// The zone is declared in a BOA-written http-scope file, NOT in the master
// render, and these consumers appear only when that file is present with
// the expected zone: no delivery order can produce an undeclared-zone
// reference, which matters because a missing zone is a whole-box nginx
// [emerg] and the upgrade path restarts nginx without a configtest.
// The file body is read once, at the amp-chain gate above, and reused here and
// by the later gates: a vhost render should not stat and slurp it per consumer.
// An absent or unreadable file yields '', so every gate below is simply FALSE.
if (!isset($boa_zones_body)) {
  $boa_zones_file = '/etc/nginx/conf.d/limit-req-zones-boa.conf';
  $boa_zones_body = @is_file($boa_zones_file)
    ? (string) @file_get_contents($boa_zones_file)
    : '';
}
$bgp_zone_ok = strpos($boa_zones_body, 'zone=bgp_flood') !== FALSE;
if ($bgp_zone_ok):
?>
###
### Background process/batch self-request storm guard. Every legitimate
### request here is POST /bgp-start/<handle>/<token> from the site itself
### (fire-and-forget, HTTP/1.0, response never read), so the two-segment
### shape is exact and anything else under the prefix is junk we can shed
### for less than today's bootstrap-per-404. Access logging must stay ON:
### the batch_guard monitor reads these lines. The bot shed sits inside
### the limit-carrying location (an outer-block `if` never runs for
### requests matched by a nested location) and runs in the rewrite phase,
### before limit_req accounting, so crawler noise cannot spend the budget.
### 444 is deliberate: the dispatcher only detects TCP-connect failures,
### so no status is visible to it and the cheapest close wins.
###
location ^~ /bgp-start/ {
  location ~* ^/bgp-start/[^/]+/[^/]+$ {
    if ( $is_bot ) {
      return 444;
    }
    limit_req zone=bgp_flood burst=50 nodelay;
    limit_req_status 444;
    set $nocache_details "Skip";
    try_files $uri @drupal;
  }
  return 444;
}

###
### Language-prefix sibling (D7 url() prepends the prefix on multilingual
### sites), mirroring the /\w\w/search and /\w\w/civicrm convention; longer
### prefixes stay fail-open exactly like those precedents.
###
location ~* ^/\w\w/bgp-start/[^/]+/[^/]+$ {
  if ( $is_bot ) {
    return 444;
  }
  limit_req zone=bgp_flood burst=50 nodelay;
  limit_req_status 444;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}
<?php endif; ?>

###
### CDN Far Future expiration support.
###
location ^~ /cdn/farfuture/ {
  access_log off;
  log_not_found off;
<?php if ($nginx_has_etag): ?>
  etag off;
<?php else: ?>
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header ETag "";
<?php endif; ?>
  gzip_http_version 1.1;
  if_modified_since exact;
  set $nocache_details "Skip";
  location ~* ^/cdn/farfuture/[^/]+/[^/]+/(?:CHANGELOG\.txt$|(?:.*/)?\.|sites/[^/]+/(?:files/)?private/|sites/.*/files/(?:backup_migrate/|config_|civicrm/(?:ConfigAndLog|custom|upload|templates_c))|(?:.*/)?vendor/composer/|(?:.*/)?composer\.(?:json|lock)$|(?:.*/)?(?:package(?:-lock)?\.json|yarn\.lock)$|(?:.*/)?(?:modules|themes|libraries)/.*\.(?:txt|md)$|.*\.(?:php|engine|config|inc|ini|info|install|make|module|profile|test|po|sh|[a-z]*sql|theme|twig|tpl|xtmpl|yml)(?:~|\.sw[op]|\.bak|\.orig|\.save)?$|.*\.[a-z]*sql(?:\.tar)?\.(?:gz|bz2|xz|zst|lz4|zip|7z|tar|tgz)$) {
    return 404;
  }
  location ~* ^/cdn/farfuture/.+\.(?:css|js|jpe?g|gif|png|ico|webp|avif|bmp|svg|swf|pdf|docx?|xlsx?|pptx?|tiff?|txt|rtf|class|otf|ttf|woff2?|eot|less)$ {
    expires max;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header X-Header "CDN Far Future Generator 1.0";
    add_header Cache-Control "no-transform, public";
    add_header Last-Modified "Wed, 20 Jan 1988 04:20:42 GMT";
    rewrite ^/cdn/farfuture/[^/]+/[^/]+/(.+)$ /$1 break;
    try_files $uri @drupal;
  }
  location ~* ^/cdn/farfuture/ {
    expires epoch;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header X-Header "CDN Far Future Generator 1.1";
    add_header Cache-Control "private, must-revalidate, proxy-revalidate";
    rewrite ^/cdn/farfuture/[^/]+/[^/]+/(.+)$ /$1 break;
    try_files $uri @drupal;
  }
  try_files $uri @drupal;
}

###
### If favicon else return error 204.
###
location = /favicon.ico {
  access_log off;
  log_not_found off;
  expires 30d;
  try_files /sites/$main_site_name/files/favicon.ico $uri =204;
}

###
### Support for https://drupal.org/project/llms_txt module
### and static file in the sites/domain/files directory.
###
location = /llms.txt {
  access_log off;
  log_not_found off;
  try_files /sites/$main_site_name/files/$host.llms.txt /sites/$main_site_name/files/llms.txt $uri @cache;
}

###
### The optional full-text companion of llms.txt, served the same way:
### a static file in the sites/domain/files directory, else the site.
###
location = /llms-full.txt {
  access_log off;
  log_not_found off;
  try_files /sites/$main_site_name/files/$host.llms-full.txt /sites/$main_site_name/files/llms-full.txt $uri @cache;
}

###
### Support for https://drupal.org/project/robotstxt module
### and static file in the sites/domain/files directory.
###
location = /robots.txt {
  access_log off;
  log_not_found off;
  try_files /sites/$main_site_name/files/$host.robots.txt /sites/$main_site_name/files/robots.txt $uri @cache;
}

###
### Support for static ads.txt file in the sites/domain/files directory.
###
location = /ads.txt {
  access_log off;
  log_not_found off;
  try_files /sites/$main_site_name/files/$host.ads.txt /sites/$main_site_name/files/ads.txt $uri =404;
}

###
### Allow local access to the FPM status page.
###
location = /fpm-status {
  access_log off;
  log_not_found off;
  allow 127.0.0.1;
  deny all;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Allow local access to the FPM ping URI.
###
location = /fpm-ping {
  access_log off;
  log_not_found off;
  allow 127.0.0.1;
  deny all;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Allow local access to support wget method in Aegir settings
### for running sites cron.
###
location = /cron.php {
  allow 127.0.0.1;
  deny all;
  auth_basic off;
  try_files $uri =404;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Allow local access to support wget method in Aegir settings
### for running sites cron in Drupal 8+ with auth_basic disabled on the fly.
### Note that this works only for auth_basic enabled in Aegir
### on the Nginx level, not for modules on the PHP level.
###
location ^~ /cron/ {
  allow 127.0.0.1;
  deny all;
  auth_basic off;
  try_files "" @modern_cron;
}

###
### Cron-only PHP entrypoint for Drupal 8+ w/ auth_basic turned off
###
location @modern_cron {
  auth_basic off;
  include fastcgi_params;
  fastcgi_param db_type   $boa_db_type;
  fastcgi_param db_name   $boa_db_name;
  fastcgi_param db_user   $boa_db_user;
  fastcgi_param db_passwd $boa_db_passwd;
  fastcgi_param db_host   $boa_db_host;
  fastcgi_param db_port   $boa_db_port;
  fastcgi_param db_creds_urlencoded $boa_db_creds_urlencoded;
  fastcgi_index index.php;
  fastcgi_param SCRIPT_FILENAME $document_root/index.php;
  fastcgi_param SCRIPT_NAME  /index.php;
  fastcgi_param DOCUMENT_URI /index.php;
  fastcgi_param QUERY_STRING $args;
  limit_conn limreq 8;
<?php if ($satellite_mode == 'boa' && !empty($boa_cron_pool_map)): ?>
  ###
  ### BOA's own cron call to a Drupal 9.5+ site goes to the account's
  ### cron-only pool (two workers, 540 s) where root's map names it; every
  ### other call goes to the request's own pool, whose limit still ends it.
  ###
  set $boa_cron_pool $user_socket;
  fastcgi_read_timeout 550s;
  fastcgi_send_timeout 550s;
  fastcgi_pass unix:/run/$boa_cron_socket.fpm.socket;
<?php elseif ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Allow local access to support wget method in Aegir settings
### for running sites cron on Backdrop (served by core/cron.php,
### with the key validated in the query string).
###
location = /core/cron.php {
  allow 127.0.0.1;
  deny all;
  auth_basic off;
  try_files $uri =404;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Send search to php-fpm early so searching for node.js will work.
### Deny bots on search uri.
###
### Three guards (in order):
###   1. $block_search_no_referrer — Tier 1: blocks bots with no referrer
###      sending known fulltext/facet search params (see server_tpl maps 1-3).
###   2. $has_excessive_facets    — Tier 2: blocks bots that fake a self-referrer
###      but still carry 6+ URL-encoded facet params (f[5]+).
###   3. limit_req (two zones)    — Tier 3: per-IP burst cap (search_limit) and
###      per-vhost global cap (search_flood) for distributed one-IP-per-request
###      floods that slip through Tiers 1 and 2.
###
### Tiers 1 and 2, the stale Chrome checks and $is_bot share one if, as the
### server level guards do; any of them refuses with 444 before the limits.
###
### BOA's zones file also caps the anonymous searches in flight per site, at
### the http level (zone boa_search_anon), for a crawl that sends each request
### from a new address under a new agent and so stays under every rate.  These
### locations only set that cap's answer: 429, not the 503 default, and not 444,
### which reaches a visitor behind Cloudflare as a 520.  Where the box sets no
### such cap the line does nothing.
###
location ^~ /search {
  set $boa_fold "$block_search_no_referrer:$block_search_root_referer:$has_excessive_facets:$block_stale_chrome_search:$is_catalina_stale_chrome:$is_bot";
  if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
    return 444;
  }
  limit_req zone=search_limit burst=5  nodelay;
  limit_req zone=search_flood burst=40 nodelay;
  limit_req_status 444;
  limit_conn_status 429;
  try_files $uri @drupal;
}

###
### Same three-tier search protection for language-prefixed paths, the same
### prefix the $boa_i18n_path map treats as localized: two letters, with an
### optional script or region suffix (/de/search, /zh-hans/search).
###
location ~* ^/[a-z][a-z](?:-[a-z]+)?/search {
  set $boa_fold "$block_search_no_referrer:$block_search_root_referer:$has_excessive_facets:$block_stale_chrome_search:$is_catalina_stale_chrome:$is_bot";
  if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
    return 444;
  }
  limit_req zone=search_limit burst=5  nodelay;
  limit_req zone=search_flood burst=40 nodelay;
  limit_req_status 444;
  limit_conn_status 429;
  try_files $uri @drupal;
}

###
### Block search-destination abuse via Drupal's login redirect mechanism.
###
### Bots send /user/login?destination=search%2F...%3Ff%5BN%5D=im_taxonomy_vid...
### to bypass all /search location guards (those guards are never evaluated when
### the request path is /user/login).  The three tiers mirror /search exactly:
###
###   1. $block_login_search_destination — Map 5+2: search payload in destination
###      param AND no referrer → definite bot (no-referer tier, Maps 5+2+6).
###   2. $has_excessive_facets           — Map 4: 6+ facets encoded inside the
###      destination value → self-referer bot tier.
###   3. limit_req search_flood          — per-vhost global cap; catches the
###      remaining self-referer / few-facet distributed bots by aggregate rate.
###
### Known bot agents ($is_bot) are refused first, as on the other dynamic
### locations; bots probing /user/login mostly send realistic UA strings, so
### the three tiers above carry the real load.
###
### set $nocache_details "Skip" bypasses Speed Booster so the login form is
### always rendered fresh (consistent with how /admin is handled).
###
location ^~ /user/login {
  set $boa_fold "$is_bot:$block_login_search_destination:$block_search_root_referer:$has_excessive_facets";
  if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
    return 444;
  }
  set $nocache_details "Skip";
  limit_req zone=search_flood burst=40 nodelay;
  limit_req_status 444;
  try_files $uri @drupal;
}

###
### Support for https://drupal.org/project/js module.
### The js.php handler exists only where the contrib js module
### ships it (D6/D7). Backdrop core admin_bar serves its menu at
### js/admin_bar/cache/* as a regular router path, so without
### js.php the request must go to the front controller instead.
###
location ^~ /js/ {
  if ( $is_bot ) {
    return 444;
  }
  error_page 418 = @drupal;
  if ( !-e $document_root/js.php ) {
    return 418;
  }
  rewrite ^/(.*)$ /js.php?q=$1 last;
}

###
### Deny access to Hostmaster web/db server node.
### It is still possible to edit or break web/db server
### node at /node/2/edit, if you know what are you doing.
###
location ^~ /hosting/c/server_master {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  return 301 $boa_visitor_scheme://$host/hosting/sites;
}

###
### Deny access to Hostmaster db server node.
### It is still possible to edit or break db server
### node at /node/4/edit, if you know what are you doing.
###
location ^~ /hosting/c/server_localhost {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  return 301 $boa_visitor_scheme://$host/hosting/sites;
}

###
### Fix for #2005116
###
location ^~ /hosting/sites {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Fix for Aegir & .info .pl domain extensions.
###
location ^~ /hosting {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Deny cache details display.
###
location ^~ /admin/settings/performance/cache-backend {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  return 301 $boa_visitor_scheme://$host/admin/settings/performance;
}

###
### Deny cache details display.
###
location ^~ /admin/config/development/performance/redis {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  return 301 $boa_visitor_scheme://$host/admin/config/development/performance;
}

###
### Deny cache details display.
###
location ^~ /admin/reports/redis {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  return 301 $boa_visitor_scheme://$host/admin/reports;
}

###
### Support for backup_migrate module download/restore/delete actions.
###
location ^~ /admin {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Don't log and avoid caching /civicrm* requests.
###
location ^~ /civicrm {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Avoid caching /civicrm* requests
###
location ~* ^/\w\w/civicrm {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Support for audio module.
###
location ^~ /audio/download {
  if ( $is_bot ) {
    return 444;
  }
  location ~* ^/audio/download/.*/.*\.(?:mp3|mp4|m4a|ogg)$ {
    if ( $is_bot ) {
      return 444;
    }
    access_log off;
    log_not_found off;
    set $nocache_details "Skip";
    try_files $uri @drupal;
  }
}

###
### Deny every hidden file and directory, as Drupal's own .htaccess does, with
### /.well-known/ allowed at the document root only: the hidden-name
### alternatives of the deny below are anchored at the start of the URI, which
### always begins with a slash, so they never match. A dot after an
### autocomplete path is the text a Drupal 7 or Backdrop visitor typed, so it
### goes on to Drupal. Logged, so the log scan counts these probes. Keep this
### ahead of every location that serves files.
###
location ~ ^/\.(?!well-known/)|^(?:(?!/[^/]*autocomplete).)+/\. {
  log_not_found off;
  return 404;
}

###
### Deny listed requests for security reasons.
###
### Deny the composer and npm manifests and lock files, as Drupal's own
### .htaccess does, ahead of the locations that serve files. Private files
### under system/files/ still go to Drupal, which checks access itself.
###
### A database dump compressed or archived after its .sql name gets the
### answer a plain .sql gets: modules write such exports under files/, and
### the static locations below would serve them. Other .gz and .zip files
### are still served.
###
### Regex locations next to each other with the same body are one location
### whose pattern is each one's pattern in (?:...), joined by '|': nginx
### tries them in file order and one location context costs about 6 KB in
### every server block. None of the bodies joined this way reads $1.
###
location ~* (?:(\.(?:git.*|htaccess|engine|config|inc|ini|info|install|make|module|profile|test|po|sh|.*sql|theme|twig|tpl(\.php)?|xtmpl|yml)(~|\.sw[op]|\.bak|\.orig|\.save)?$|^(\..*|Entries.*|Repository|Root|Tag|Template|composer\.(json|lock))$|^#.*#$|\.php(~|\.sw[op]|\.bak|\.orig|\.save))$)|(?:\.[a-z]*sql(?:\.tar)?\.(?:gz|bz2|xz|zst|lz4|zip|7z|tar|tgz)$)|(?:^(?!(?:/[^/]+)?/system/files/).*composer\.(json|lock)$) {
  access_log off;
  log_not_found off;
  return 404;
}
location ~* ^(?!(?:/[^/]+)?/system/files/).*/(?:package(?:-lock)?\.json|yarn\.lock)$ {
  log_not_found off;
  return 404;
}
location ^~ /vendor/composer/ {
  access_log off;
  log_not_found off;
  return 404;
}
location = /CHANGELOG.txt {
  access_log off;
  log_not_found off;
  return 404;
}

###
### Deny listed requests for security reasons: text files of extensions and
### CiviCRM's private directories.
###
location ~* (?:/(?:modules|themes|libraries)/.*\.(?:txt|md)$)|(?:^/sites/.*/files/civicrm/(?:ConfigAndLog|custom|upload|templates_c)) {
  access_log off;
  log_not_found off;
  return 404;
}

###
### Deny direct access to backups.
###
location ~* ^/sites/.*/files/backup_migrate/ {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  deny all;
}

###
### Deny direct access to config files in Drupal 8+.
###
location ~* ^/sites/.*/files/config_.* {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  deny all;
}

###
### No PHP source from a files directory, whatever location would take it.
###
location ~* ^/sites/[^/]+/files/.+\.php$ {
  access_log off;
  log_not_found off;
  return 404;
}

###
### [Option] Deny public access to webform uploaded files
### for privacy reasons and to prevent phishing attacks.
### The files uploaded should be available only via SFTP.
###
location ~* (?:^/sites/[^/]+/files/webform/)|(?:^/files/webform/) {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  expires 99s;
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header Cache-Control "public, must-revalidate, proxy-revalidate";
  try_files $uri =404;
  ### to deny the access replace the last line with:
  ### return 404;
}

###
### Deny often flooded URI for performance reasons
###
location = /autodiscover/autodiscover.xml {
  access_log off;
  log_not_found off;
  return 404;
}

###
### Deny some not supported URI like cgi-bin on the Nginx level.
###
location ~* (?:cgi-bin|vti-bin) {
  access_log off;
  log_not_found off;
  return 404;
}

###
### Deny bots on some weak modules uri. A site's private directories are left
### to the private-download locations, here and in the file-serving locations
### down to the local include below.
###
location ~* ^(?!/sites/[^/]+/(?:files/)?private/).*(?:validation|aggregator|vote_up_down|captcha|vbulletin|glossary/|flag\/flag) {
  location ~* \.php$ {
    return 404;
  }
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  try_files $uri @drupal;
}

###
### Responsive Images support.
### https://drupal.org/project/responsive_images
###
location ~* ^(?!/sites/[^/]+/(?:files/)?private/).*\.r\.(?:jpe?g|png|gif) {
  location ~* \.php$ {
    return 404;
  }
  if ( $http_cookie ~* "rwdimgsize=large" ) {
    rewrite ^/(.*)/mobile/(.*)\.r(\.(?:jpe?g|png|gif))$ /$1/desktop/$2$3 last;
  }
  rewrite ^/(.*)\.r(\.(?:jpe?g|png|gif))$ /$1$2 last;
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Adaptive Image Styles support.
### https://drupal.org/project/ais
###
location ~* ^(?!/sites/[^/]+/(?:files/)?private/).*/(?:.+)/files/(css|js|styles)/adaptive/(?:.+)$ {
  location ~* \.php$ {
    return 404;
  }
  if ( $http_cookie ~* "ais=(?<ais_cookie>[a-z0-9-_]+)" ) {
    rewrite ^/(.+)/files/(css|js|styles)/adaptive/(.+)$ /$1/files/$2/$ais_cookie/$3 last;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### The files/styles support.
###
location ~* ^(?!/sites/[^/]+/(?:files/)?private/).*/sites/.*/files/(css|js|styles)/(.*)$ {
  location ~* \.php$ {
    return 404;
  }
  access_log off;
  log_not_found off;
  expires max;
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header Cache-Control "public";
  try_files /sites/$main_site_name/files/$1/$2 $uri @drupal;
}

###
### The s3/files/styles (s3fs) support.
###
location ~* ^(?!/sites/[^/]+/(?:files/)?private/).*?/s3/files/(css|js|styles)/(.*)$ {
  location ~* \.php$ {
    return 404;
  }
  access_log off;
  log_not_found off;
  expires max;
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header Cache-Control "public";
  try_files /sites/$main_site_name/files/$1/$2 $uri @drupal;
}

###
### The files/imagecache support.
###
location ~* ^(?!/sites/[^/]+/(?:files/)?private/).*/sites/.*/files/imagecache/(?<ic>.*)$ {
  location ~* \.php$ {
    return 404;
  }
  access_log off;
  log_not_found off;
  expires max;
  # fix common problems with old paths after import from standalone to Aegir multisite
  rewrite ^/sites/(.*)/files/imagecache/(.*)/sites/default/files/(.*)$ /sites/$main_site_name/files/imagecache/$2/$3 last;
  rewrite ^/sites/(.*)/files/imagecache/(.*)/files/(.*)$               /sites/$main_site_name/files/imagecache/$2/$3 last;
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header Cache-Control "public";
  try_files /sites/$main_site_name/files/imagecache/$ic $uri @drupal;
}

###
### Send requests with /external/ and /system/ URI keywords to @drupal.
###
location ~* ^(?!/sites/[^/]+/(?:files/)?private/).*/(?:external|system)/ {
  location ~* \.php$ {
    if ( -f $request_filename ) {
      return 404;
    }
    set $nocache_details "Skip";
    try_files "" @drupal;
  }
  access_log off;
  log_not_found off;
  expires 30d;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Include local configuration override if exists.
###
include  <?php print $aegir_root; ?>/config/server_master/nginx/post.d/nginx_vhost_include*;

###
### Private downloads are always sent to the drupal backend.
### Note: this location doesn't work with X-Accel-Redirect.
###
location ~* ^/sites/.*/files/private/ {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  rewrite ^/sites/.*/files/private/(.*)$ $boa_visitor_scheme://$host/system/files/private/$1 permanent;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Deny direct access to private downloads in sites/domain/private, and
### also for short, rewritten URLs.
### Note: this location works with X-Accel-Redirect.
###
location ~* (?:^/sites/.*/private/)|(?:/files/private/) {
  internal;
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
}

###
### Wysiwyg Fields support.
###
location ~* wysiwyg_fields/(?:plugins|scripts)/.*\.(?:js|css) {
  access_log off;
  log_not_found off;
  try_files $uri @drupal;
}

###
### Advagg_css and Advagg_js support.
###
location ~* files/advagg_(?:css|js)/ {
  location ~* \.php$ {
    return 404;
  }
  expires max;
  access_log off;
  log_not_found off;
<?php if ($nginx_has_etag): ?>
  etag off;
<?php else: ?>
  add_header ETag "";
<?php endif; ?>
  rewrite ^/files/advagg_(.*)/(.*)$ /sites/$main_site_name/files/advagg_$1/$2 last;
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header X-Header "AdvAgg Generator 2.0";
  add_header Cache-Control "max-age=31449600, no-transform, public";
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Make css files compatible with boost caching. The if below is true for
### a POST or for a $cache_uid neither empty nor "0": the session id can
### hold any text, so it comes last and is read whole after the first ':'.
###
location ~* \.css$ {
  set $boa_fold "$request_method:$cache_uid";
  if ( $boa_fold ~ "^POST:|^[^:]*:(?!0?\z)" ) {
    return 405;
  }
  error_page  405 = @uncached;
  access_log off;
  log_not_found off;
  expires max; #if using aggregator
  try_files /cache/perm/$host${uri}_.css $uri =404;
}

###
### Support for dynamic /sw.js requests. See #2982073 on drupal.org
###
location = /sw.js {
  try_files $uri @drupal;
}

###
### Make js files compatible with boost caching.
###
location ~* \.(?:js|htc)$ {
  set $boa_fold "$request_method:$cache_uid";
  if ( $boa_fold ~ "^POST:|^[^:]*:(?!0?\z)" ) {
    return 405;
  }
  error_page  405 = @uncached;
  access_log off;
  log_not_found off;
  expires max; # if using aggregator
  try_files /cache/perm/$host${uri}_.js $uri =404;
}

###
### Support for dynamic .json requests. It stays ahead of the static .json
### location below on purpose, so a .json under sites/*/files that does not
### exist as a file still reaches Drupal.
###
location ~* \.json$ {
  try_files $uri @drupal;
}

###
### Support for static .json files with fast 404 +Boost compatibility.
###
location ~* ^/sites/.*/files/.*\.json$ {
  if ( $cache_uid ) {
    return 405;
  }
  error_page  405 = @uncached;
  access_log off;
  log_not_found off;
  expires max; ### if using aggregator
  try_files /cache/normal/$host${uri}_.json $uri =404;
}

###
### Helper location to bypass boost static files cache for logged in users.
###
location @uncached {
  access_log off;
  log_not_found off;
  expires max; # max if using aggregator, otherwise sane expire time
}

###
### Map /files/ shortcut early to avoid overrides in other locations.
###
location ^~ /files/ {

  ###
  ### No hidden file or directory under the short /files/ URIs either.
  ###
  location ~ /\. {
    log_not_found off;
    return 404;
  }

  ###
  ### Sub-location to support Flash Video (FLV) files with short URIs.
  ###
  location ~* /files/.+\.flv$ {
    flv;
    expires 30d;
    access_log off;
    log_not_found off;
    rewrite ^/files/(.*)$  /sites/$main_site_name/files/$1 last;
    try_files $uri =404;
  }

  ###
  ### Sub-location to support H.264/AAC files with short URIs.
  ###
  location ~* /files/.+\.(?:mp4|m4a)$ {
    mp4;
    mp4_buffer_size 1m;
    mp4_max_buffer_size 5m;
    expires 30d;
    access_log off;
    log_not_found off;
    rewrite ^/files/(.*)$  /sites/$main_site_name/files/$1 last;
    try_files $uri =404;
  }

  ###
  ### Sub-location to support files/css with short URIs.
  ###
  location ~* /files/css/(.*)$ {
    access_log off;
    log_not_found off;
    expires max;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header Cache-Control "public";
    rewrite ^/files/(.*)$  /sites/$main_site_name/files/$1 last;
    try_files /sites/$main_site_name/files/css/$1 $uri @drupal;
  }

  ###
  ### Sub-location to support files/js with short URIs.
  ###
  location ~* /files/js/(.*)$ {
    access_log off;
    log_not_found off;
    expires max;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header Cache-Control "public";
    rewrite ^/files/(.*)$  /sites/$main_site_name/files/$1 last;
    try_files /sites/$main_site_name/files/js/$1 $uri @drupal;
  }

  ###
  ### Sub-location to support files/styles with short URIs.
  ###
  location ~* /files/(css|js|styles)/(.*)$ {
    access_log off;
    log_not_found off;
    expires max;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header Cache-Control "public";
    rewrite ^/files/(.*)$  /sites/$main_site_name/files/$1 last;
    try_files /sites/$main_site_name/files/$1/$2 $uri @drupal;
  }

  ###
  ### Sub-location to support files/imagecache with short URIs.
  ###
  location ~* /files/imagecache/(.*)$ {
    access_log off;
    log_not_found off;
    expires max;
    # fix common problems with old paths after import from standalone to Aegir multisite
    rewrite ^/files/imagecache/(.*)/sites/default/files/(.*)$ /sites/$main_site_name/files/imagecache/$1/$2 last;
    rewrite ^/files/imagecache/(.*)/files/(.*)$               /sites/$main_site_name/files/imagecache/$1/$2 last;
    rewrite ^/sites/(.*)/files/imagecache/(.*)/sites/(.*)/files/(.*)$ /sites/$main_site_name/files/imagecache/$2/$4 last;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header Cache-Control "public";
    rewrite ^/files/(.*)$  /sites/$main_site_name/files/$1 last;
    try_files /sites/$main_site_name/files/imagecache/$1 $uri @drupal;
  }

  location ~* ^.+\.(?:pdf|jpe?g|gif|png|ico|webp|avif|bmp|svg|swf|docx?|xlsx?|pptx?|tiff?|txt|rtf|vcard|vcf|bat|dll|class|otf|ttf|woff2?|eot|less|avi|mpe?g|mov|wmv|mp3|ogg|ogv|wav|oga|opus|flac|aac|weba|webm|mkv|m4v|vtt|midi|zip|tar|t?gz|rar|dmg|exe|apk|pxl|ipa|css|js|map)$ {
    expires 30d;
    access_log off;
    log_not_found off;
    rewrite ^/files/(.*)$  /sites/$main_site_name/files/$1 last;
    try_files $uri =404;
  }
  try_files $uri @cache;
}

###
### Map /downloads/ shortcut early to avoid overrides in other locations.
###
location ^~ /downloads/ {
  location ~ /\. {
    log_not_found off;
    return 404;
  }
  location ~* ^.+\.(?:pdf|jpe?g|gif|png|ico|webp|avif|bmp|svg|swf|docx?|xlsx?|pptx?|tiff?|txt|rtf|vcard|vcf|bat|dll|class|otf|ttf|woff2?|eot|less|avi|mpe?g|mov|wmv|mp3|ogg|ogv|wav|oga|opus|flac|aac|weba|webm|mkv|m4v|vtt|mp4|m4a|flv|midi|zip|tar|t?gz|rar|dmg|exe|apk|pxl|ipa|map)$ {
    expires 30d;
    access_log off;
    log_not_found off;
    rewrite ^/downloads/(.*)$  /sites/$main_site_name/files/downloads/$1 last;
    try_files $uri =404;
  }
  try_files $uri @cache;
}

###
### Serve audio and video files directly, with a long send timeout. A player
### or a CDN edge reads far ahead of playback and then reads nothing at all
### until the listener catches up, which takes many minutes on an audio file.
### The http-level timeout between two writes would close the response in the
### meantime, and behind a CDN the listener then gets a file cut short long
### after the fact. Short /files/ and /downloads/ URIs arrive here through
### their own rewrite. Keep this location ahead of the static one below.
###
location ~* ^.+\.(?:mp3|ogg|oga|ogv|opus|wav|flac|aac|weba|webm|avi|mpe?g|mov|wmv|mkv|m4v)$ {
  send_timeout 3600s;
  expires 30d;
  access_log off;
  log_not_found off;
  rewrite ^/images/(.*)$  /sites/$main_site_name/files/images/$1 last;
  rewrite ^/.+/sites/.+/files/(.*)$  /sites/$main_site_name/files/$1 last;
  try_files $uri @legacy_files;
}

###
### Serve & no-log static files & images directly,
### without all standard drupal rewrites, php-fpm etc.
###
location ~* ^.+\.(?:pdf|jpe?g|gif|png|ico|webp|avif|bmp|svg|swf|docx?|xlsx?|pptx?|tiff?|txt|rtf|vcard|vcf|bat|dll|class|otf|ttf|woff2?|eot|less|avi|mpe?g|mov|wmv|mp3|ogg|ogv|wav|midi|zip|tar|t?gz|rar|dmg|exe|apk|pxl|ipa|map)$ {
  expires 30d;
  access_log off;
  log_not_found off;
  rewrite ^/images/(.*)$  /sites/$main_site_name/files/images/$1 last;
  rewrite ^/.+/sites/.+/files/(.*)$  /sites/$main_site_name/files/$1 last;
  try_files $uri @legacy_files;
}

###
### Serve bigger media/static/archive files directly,
### without all standard drupal rewrites, php-fpm etc.
###
location ~* ^.+\.(?:avi|mpe?g|mov|wmv|ogg|ogv|webm|zip|tar|t?gz|rar|dmg|exe|apk|pxl|ipa)$ {
  expires 30d;
  access_log off;
  log_not_found off;
  rewrite ^/.+/sites/.+/files/(.*)$  /sites/$main_site_name/files/$1 last;
  try_files $uri @legacy_files;
}

###
### Serve & no-log some static files directly,
### but only from the files directory to not break
### dynamically created pdf files or redirects for
### legacy URLs with asp/aspx extension.
###
location ~* ^/sites/.+/files/.+\.(?:pdf|aspx?)$ {
  expires 30d;
  access_log off;
  log_not_found off;
  try_files $uri @legacy_files;
}

###
### Old public-file addresses. A site that came from elsewhere keeps links to
### /sites/default/files/..., a renamed site to /sites/<old-name>/files/...,
### and neither path exists on this platform. A request for one that the
### static locations above found nothing for is answered from the site's own
### files directory, 404 when it is not there either (no second rewrite).
### Only those locations reach here, after their own try_files, so the
### private, backup_migrate and config_ locations ahead of them have already
### taken what they refuse; a .php name never matches them at all.
###
location @legacy_files {
  expires 30d;
  access_log off;
  log_not_found off;
  rewrite ^/sites/[^/]+/files/(.*)$ /sites/$main_site_name/files/$1 break;
  return 404;
}

###
### Pseudo-streaming server-side support for Flash Video (FLV) files.
###
location ~* ^.+\.flv$ {
  flv;
  send_timeout 3600s;
  expires 30d;
  access_log off;
  log_not_found off;
  try_files $uri =404;
}

###
### Pseudo-streaming server-side support for H.264/AAC files.
###
location ~* ^.+\.(?:mp4|m4a)$ {
  mp4;
  mp4_buffer_size 1m;
  mp4_max_buffer_size 5m;
  send_timeout 3600s;
  expires 30d;
  access_log off;
  log_not_found off;
  try_files $uri =404;
}

###
### Serve & no-log some static files as is, without forcing default_type.
###
location ~* /(?:cross-?domain)\.xml$ {
  access_log off;
  log_not_found off;
  expires 30d;
  try_files $uri =404;
}

###
### Allow some known php files (like serve.php in the ad module).
###
location ~* /(?:modules|libraries)/(?:contrib/)?(?:ad|tinybrowser|f?ckeditor|tinymce|wysiwyg_spellcheck|ecc|civicrm|fbconnect|radioactivity|statistics)/.*\.php$ {
  limit_conn limreq 88;
  access_log off;
  log_not_found off;
  if ( $is_bot ) {
    return 444;
  }
  try_files $uri =404;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Deny crawlers and never cache known AJAX requests.
###
location ~* /(?:ahah|ajax|batch|autocomplete|progress/|x-progress-id|js/.*) {
  location ~* \.php$ {
    return 404;
  }
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Serve & no-log static helper files used in some wysiwyg editors.
###
location ~* ^/sites/.*/(?:modules|libraries)/(?:contrib/)?(?:tinybrowser|f?ckeditor|tinymce|flowplayer|jwplayer|videomanager)/.*\.(?:html?|xml)$ {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  expires 30d;
  try_files $uri =404;
}

###
### Serve & no-log any not specified above static files directly.
###
location ~* ^/sites/.*/files/ {
  location ~* \.php$ {
    return 404;
  }
  access_log off;
  log_not_found off;
  expires 30d;
  try_files $uri =404;
}

###
### Make feeds compatible with boost caching and set correct mime type.
###
location ~* \.xml$ {
  location ~* ^/autodiscover/autodiscover\.xml {
    access_log off;
    log_not_found off;
    return 400;
  }
  set $boa_fold "$request_method:$cache_uid";
  if ( $boa_fold ~ "^POST:|^[^:]*:(?!0?\z)" ) {
    return 405;
  }
  error_page 405 = @drupal;
  access_log off;
  log_not_found off;
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header X-Header "Boost Citrus 1.0";
  add_header Expires "Tue, 24 Jan 1984 08:00:00 GMT";
  add_header Cache-Control "no-store, no-cache, must-revalidate, post-check=0, pre-check=0";
  charset utf-8;
  types { }
  default_type text/xml;
  try_files /cache/normal/$host${uri}_.xml /cache/normal/$host${uri}_.html $uri @drupal;
}

###
### Deny bots on never cached uri.
###
location ~* (?:^/(?:admin|user|cart|checkout|logout))|(?:^/\w\w/(?:admin|user|cart|checkout|logout)) {
  if ( $is_bot ) {
    return 444;
  }
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Protect from DoS attempts on never cached uri.
###
location ~* ^/(?:.*/)?(?:node/[0-9]+/edit|node/add|comment/reply) {
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Protect from DoS attempts on never cached uri.
###
location ~* ^/(?:.*/)?(?:node/[0-9]+/delete|approve) {
  if ($cache_uid = '') {
    return 403;
  }
  if ( $is_bot ) {
    return 444;
  }
  access_log off;
  log_not_found off;
  set $nocache_details "Skip";
  try_files $uri @drupal;
}

###
### Support for ESI microcaching: http://groups.drupal.org/node/197478.
###
### This may enhance not only anonymous visitors, but also
### logged in users experience, as it allows you to separate
### microcache for ESI/SSI includes (valid for just 5 seconds)
### from both default Speed Booster cache for anonymous visitors
### (valid by default for 10s or 1h, unless purged on demand via
### recently introduced Purge/Expire modules) and also from
### Speed Booster cache per logged in user (valid for 10 seconds).
###
### Now you have three different levels of Speed Booster cache
### to leverage and deliver the 'live content' experience for
### all visitors, and still protect your server from DoS or
### simply high load caused by unexpected high traffic etc.
###
location ~ ^/(?<esi>esi/.*)"$ {
  ssi on;
  ssi_silent_errors on;
  internal;
  limit_conn limreq 888;
  add_header Cache-Control "no-store, no-cache, must-revalidate, post-check=0, pre-check=0";
  ###
  ### Set correct, local $uri.
  ###
  fastcgi_param QUERY_STRING q=$esi;
  fastcgi_param SCRIPT_FILENAME $document_root/index.php;
  fastcgi_param HTTP_HOST $host;
  ### This location declares its own minimal param set (no fastcgi_params
  ### include, no inheritance), so the scheme must be passed explicitly.
  fastcgi_param REQUEST_SCHEME $scheme;
  fastcgi_param db_type   $boa_db_type;
  fastcgi_param db_name   $boa_db_name;
  fastcgi_param db_user   $boa_db_user;
  fastcgi_param db_passwd $boa_db_passwd;
  fastcgi_param db_host   $boa_db_host;
  fastcgi_param db_port   $boa_db_port;
  fastcgi_param db_creds_urlencoded $boa_db_creds_urlencoded;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass  unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass  127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass  unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
  ###
  ### Use Nginx cache for all visitors.
  ###
  set $nocache "";
  if ( $http_cookie ~* "NoCacheID" ) {
    set $nocache "NoCache";
  }
  if ( $http_user_agent ~* (?:Pingdom|UptimeRobot|uptime|monitor|statuscake|site24x7|hetrix|freshping|nodeping|updown) ) {
    set $nocache "NoCache";
  }
  fastcgi_cache speed;
  fastcgi_cache_methods GET HEAD;
  fastcgi_cache_min_uses 1;
  ### The Origin of a CORS request is part of the key: a site allowing two or
  ### more origins answers each with its own, and an ordinary visit sends none.
  ### The visitor's country is part of it only on a vhost opted in to
  ### per-country copies; the value is empty on every other vhost.
  fastcgi_cache_key "$scheme$is_bot$device$host$request_method$key_uri$cache_uid$http_x_forwarded_proto$sent_http_x_local_proto$cookie_respimg$http_origin<?php print $boa_geo_key_part; ?>";
  fastcgi_cache_valid 200 10s;
  fastcgi_cache_valid 301 302 403 404 1s;
  fastcgi_cache_valid any 1s;
  fastcgi_cache_lock on;
  fastcgi_ignore_headers Cache-Control Expires Vary;
  fastcgi_pass_header Set-Cookie;
  fastcgi_pass_header X-Accel-Expires;
  fastcgi_pass_header X-Accel-Redirect;
  ###
  ### A response that sends X-Force-Nocache (YES; any value but 0) is not
  ### stored. The test belongs here: fastcgi_no_cache is read once the
  ### response headers exist, while an if in the location runs before them.
  ###
  fastcgi_no_cache $cookie_NoCacheID $http_authorization $nocache $upstream_http_x_force_nocache;
  fastcgi_cache_bypass $cookie_NoCacheID $http_authorization $nocache;
  ### No http_500: a 5xx is cached for 1s and refreshed every window (the error
  ### microcache); served stale it replayed the first 500 for as long as the
  ### upstream kept failing. PHP down or slow still gets the last good copy.
  fastcgi_cache_use_stale error invalid_header timeout updating;
  expires epoch;
}

###
### A 405 goes to Drupal: a static file asked for with a method other than
### GET or HEAD, and the autocomplete workaround in the catch-all below.
###
error_page 405 = @drupal;

###
### Catch all unspecified requests.
###
location / {
  if ( $http_user_agent ~* wget ) {
    return 444;
  }
  ###
  ### Workaround for https://www.drupal.org/node/2599326. Here, not at
  ### server level, where it also took the paths of the subdirectory sites
  ### this server includes and sent them to this site's Drupal.
  ###
  if ( $args ~* "/autocomplete/" ) {
    return 405;
  }
  ###
  ### Allow but rate-limit AI search/index, user-triggered and utility bots on
  ### the main content surface.  Empty-key maps mean only these AI classes are
  ### counted; all other traffic is unaffected.  Keyed per vendor (UA-derived
  ### $ai_*_limit_key), NOT per client IP: one assistant job fans out across
  ### many IPs, so only a shared per-vendor key caps the aggregate.  Training
  ### and forged AI are already 444'd above.
  ###
  limit_req zone=ai_search  burst=5 nodelay;
  limit_req zone=ai_user    burst=20 nodelay;
  limit_req zone=ai_utility burst=10 nodelay;
  limit_req_status 444;
  try_files $uri @cache;
}

###
### Boost compatible cache check.
###
location @cache {
  if ( $request_method = POST ) {
    set $nocache_details "Method";
    return 405;
  }
  if ( $args ~* "nocache=1" ) {
    set $nocache_details "Args";
    return 405;
  }
  if ( $http_cookie ~* "NoCacheID" ) {
    set $nocache_details "AegirCookie";
    return 405;
  }
  if ( $cache_uid ) {
    set $nocache_details "DrupalCookie";
    return 405;
  }
  if ( $http_user_agent ~* (?:Pingdom|UptimeRobot|uptime|monitor|statuscake|site24x7|hetrix|freshping|nodeping|updown) ) {
    set $nocache_details "Monitor";
    return 405;
  }
  error_page 405 = @drupal;
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
  add_header X-Header "Boost Citrus 1.0";
  add_header Expires "Tue, 24 Jan 1984 08:00:00 GMT";
  add_header Cache-Control "no-store, no-cache, must-revalidate, post-check=0, pre-check=0";
  charset utf-8;
  try_files /cache/normal/$host${uri}_$args.html @drupal;
}

###
### Send all not cached requests to drupal with clean URLs support.
###
location @drupal {

  ###
  ### Detect Drupal core variant
  ###
  set $core_detected "Legacy";
  set $location_detected "Nowhere";

  if ( -e $document_root/web.config ) {
    set $core_detected "Regular";
  }
  if ( -e $document_root/core ) {
    set $core_detected "Modern";
  }

  ###
  ### Drupal core specific location switch
  ###
  error_page 402 = @legacy;
  if ( $core_detected = Legacy ) {
    return 402;
  }
  error_page 406 = @regular;
  if ( $core_detected = Regular ) {
    return 406;
  }
  error_page 418 = @modern;
  if ( $core_detected = Modern ) {
    return 418;
  }

  ###
  ### Fallback to regular / D7 style rewrite
  ###
  set $location_detected "Fallback";
  rewrite ^ /index.php?$query_string? last;
}

###
### Special location for Drupal 6.
###
location @legacy {
  set $location_detected "Legacy";
  rewrite ^/(.*)$ /index.php?q=$1 last;
}

###
### Special location for Drupal 7.
###
location @regular {
  set $location_detected "Regular";
  rewrite ^ /index.php?$query_string? last;
}

###
### Special location for Drupal 8+.
###
location @modern {
  set $location_detected "Modern";
  ###
  ### A method other than GET or HEAD on a path that is an existing file goes
  ### to Drupal, which answers it (a 404, or its own 405 with Allow), the way
  ### the Drupal 6 and 7 locations always did. Trying the file first handed
  ### the request to the static handler, whose 405 came back here through
  ### error_page, and nginx ended that loop in a 500.
  ###
  if ( $request_method !~ ^(?:GET|HEAD)$ ) {
    rewrite ^ /index.php?$query_string? last;
  }
  try_files $uri @modern_to_index;
}

###
### Reach /index.php by rewrite, not by the internal redirect a try_files URI
### fallback performs: that restarts at the server level, where
### set $nocache_details "Cache" runs again and erases a location's "Skip".
###
location @modern_to_index {
  rewrite ^ /index.php?$query_string? last;
}

###
### Send all non-static requests to php-fpm, restricted to known php file.
###
location = /index.php {

  limit_conn limreq 88;

  ###
  ### Tier-A distributed-i18n-flood guardrail.  Every dynamic request — including
  ### localized clean URLs after the internal rewrite to /index.php — funnels
  ### through this location, so it is the single chokepoint where the anonymous
  ### localized request class can be capped before it reaches php-fpm.  The
  ### $boa_i18n_anon_key (http{} maps in server.tpl.php) is non-empty only for an
  ### anonymous request to a localized path on a guarded vhost (guarding is on by
  ### default; a host can be opted out), so English, authenticated and opted-out
  ### traffic is never counted.  Bounding the
  ### IN-FLIGHT count of this class per vhost bounds the share of the shared
  ### per-account FPM pool a distributed translation-path flood can ever hold.
  ### Default 24 (~1/8 of a 192-worker pool); tune via the nginx_i18n_anon_conn
  ### option.  444 (set below) sheds excess instantly, at ~no cost.  Static files
  ### under /xx/ never reach here (served by their own locations), so they are
  ### correctly excluded.
  ###
<?php
  $i18n_anon_conn = (int) drush_get_option('nginx_i18n_anon_conn', 24);
  if ($i18n_anon_conn < 1) {
    $i18n_anon_conn = 24;
  }
?>
  limit_conn boa_i18n_anon <?php print $i18n_anon_conn; ?>;
  limit_conn_status 444;

<?php
  $perhost_zone_ok = isset($boa_zones_body)
    && strpos($boa_zones_body, 'zone=boa_perhost_anon') !== FALSE;
  $perhost_anon_conn = (int) drush_get_option('nginx_perhost_anon_conn', 0);
  if ($perhost_anon_conn < 1 || $perhost_anon_conn > 65535) {
    // No operator value: the cap BOA writes for this account's PHP pool
    // (1.5 x pm.max_children, kept between 64 and 300), else the fixed 100.
    $perhost_anon_conn = 100;
    $perhost_cap_file = '/data/conf/' . $script_user . '_perhost_anon_conn.txt';
    if ($script_user && @is_file($perhost_cap_file)) {
      $perhost_cap = (int) trim((string) @file_get_contents($perhost_cap_file));
      if ($perhost_cap >= 64 && $perhost_cap <= 300) {
        $perhost_anon_conn = $perhost_cap;
      }
    }
  }
  if ($perhost_zone_ok):
?>
  ###
  ### General anonymous-render guardrail.  The i18n cap above bounds one
  ### expensive request class; this one bounds the page-render total.  (Scope,
  ### stated precisely: every PAGE request lands here, including clean URLs
  ### after the internal rewrite through @drupal/@legacy/@regular/@modern.
  ### Other fastcgi entry points in this file -- cron, xmlrpc, the ESI
  ### microcache and friends -- have their own locations and are NOT counted.)  An observed
  ### distributed scraper swarm presented a single spoofed browser user-agent
  ### across ~270 client IPs at ~1.4 requests each against one vhost, every
  ### response a 200 from ordinary content routes: not an AI vendor, not a
  ### declared bot (so it received the short human cache window rather than the
  ### long crawler one), not bad-status, and far too thin per IP for any per-IP
  ### control.  The renders piled up until each took longer than the front
  ### cache's own TTL and lock timeout, at which point waiting requests stopped
  ### waiting and rendered too — a feedback loop the cache cannot break out of
  ### by itself.  Capping the IN-FLIGHT anonymous render count per vhost keeps
  ### render time inside that horizon, which is what keeps the front cache
  ### effective; it is deliberately the only control here that does not
  ### classify the client, because that class cannot be classified.
  ###
  ### The zone and its key maps are declared in the BOA-written http-scope
  ### file, NOT in the master render, and this consumer appears only when
  ### that file is present with the expected zone -- so no delivery order
  ### can produce an undeclared-zone reference, which matters because a missing
  ### zone is a whole-box nginx [emerg] and the upgrade path restarts nginx
  ### without a configtest.  (Same contract as the bgp_flood zone above.)
  ### The key is $host for anonymous requests and EMPTY for authenticated
  ### ones, by session cookie or by Authorization header, so an editor, an
  ### admin or a token-authenticated client is never shed while a flood is
  ### being trimmed.
  ###
  ### The shed status is the location-wide 444 set above, NOT 503:
  ### limit_conn_status is one-per-context, and the scan_nginx i18n detector
  ### counts those 444s (_NGINX_I18N_FLOOD_C444_THRESHOLD) as its Tier-A
  ### shedding signal — forcing 503 here would silently blind that detector.
  ### Shedding at 444 also keeps this guardrail visible to the IDS.
  ###
  ### The cap follows the account's FPM pool: BOA writes 1.5x its
  ### pm.max_children, kept between 64 and 300, to a file this render reads
  ### (the render cannot read the pool itself).  The floor of 64 keeps a tiny
  ### pool from cutting a visitor's first image-style renders; the busiest
  ### legitimate per-vhost peak measured on a production box was 13-57 over a
  ### full day, an observed flood 417.  The nginx_perhost_anon_conn option
  ### overrides it per instance; with no file it stays the fixed 100.
  ###
  limit_conn boa_perhost_anon <?php print $perhost_anon_conn; ?>;
<?php endif; ?>

  ###
  ### Detect supported no-cache exceptions
  ###
  if ( $request_method = POST ) {
    set $nocache_details "Method";
  }
  if ( $args ~* "nocache=1" ) {
    set $nocache_details "Args";
  }
  if ( $http_cookie ~* "NoCacheID" ) {
    set $nocache_details "AegirCookie";
  }
  ###
  ### The debug headers below report THAT a session cookie or an
  ### Authorization header was sent, never its value: a response header is
  ### readable by same-origin script, the HttpOnly session cookie is not.
  ###
  set $debug_session_flag "";
  set $debug_auth_flag "";
  if ( $cache_uid ) {
    set $nocache_details "DrupalCookie";
    set $debug_session_flag "Session";
  }
  if ( $http_authorization ) {
    set $debug_auth_flag "Present";
  }
  ###
  ### Uptime monitors always reach the backend: never served from the cache
  ### nor stored in it, so a monitor never reads a crawler's cached copy and
  ### a backend that is down is never hidden behind a stale one.
  ###
  if ( $http_user_agent ~* (?:Pingdom|UptimeRobot|uptime|monitor|statuscake|site24x7|hetrix|freshping|nodeping|updown) ) {
    set $nocache_details "Monitor";
  }

  ###
  ### Use Nginx cache for all visitors by default.
  ###
  set $nocache "";
  if ( $nocache_details ~ (?:AegirCookie|Args|Skip|Monitor) ) {
    set $nocache "NoCache";
  }

  ###
  ### Add headers for debugging
  ###
  add_header X-Debug-NoCache-Switch "$nocache";
  add_header X-Debug-NoCache-Auth "$debug_auth_flag";
  add_header X-Debug-NoCache-Cookie "$cookie_NoCacheID";
  add_header X-Device "$device";
  add_header X-GeoIP-Country-Code "$geoip_country_code";
  add_header X-GeoIP-Country-Name "$geoip_country_name";
  add_header X-Core-Variant "$core_detected";
  add_header X-Loc-Where "$location_detected";
  add_header X-Http-Pragma "$http_pragma";
  add_header X-Arg-Nocache "$arg_nocache";
  add_header X-Arg-Comment "$arg_comment";
  add_header X-Speed-Cache "$upstream_cache_status";
  add_header X-Speed-Cache-UID "$debug_session_flag";
  add_header X-Speed-Cache-Key "$key_uri";
<?php if ($boa_geo_key_part): ?>
  add_header X-Speed-Cache-Geo "$boa_geo_key";
<?php endif; ?>
  add_header X-NoCache "$nocache_details";
  add_header X-This-Proto "$http_x_forwarded_proto";
  add_header X-Server-Name "$main_site_name";

<?php if ($nginx_has_http3): ?>
  add_header Alt-Svc 'h3=":443"; ma=86400';
<?php endif; ?>

  add_header Cache-Control "no-store, no-cache, must-revalidate, post-check=0, pre-check=0";

  ###
  ### Basic security/privacy headers.
  ###
  add_header Referrer-Policy "no-referrer-when-downgrade";

  try_files $uri =404; ### check for existence of php file first

  ###
  ### Drupal's own 405 goes to the client as sent, with its Allow header.
  ### The server-level error_page 405 is for nginx's own 405s; inherited
  ### here it took Drupal's answer back through @drupal.
  ###
  fastcgi_intercept_errors off;

  ###
  ### FastCGI
  ###
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass  unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass  127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass  unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
  fastcgi_cache speed;
  fastcgi_cache_methods GET HEAD; ### Nginx default, but added for clarity
  fastcgi_cache_min_uses 1;
  ### The Origin of a CORS request is part of the key: a site allowing two or
  ### more origins answers each with its own, and an ordinary visit sends none.
  ### The visitor's country is part of it only on a vhost opted in to
  ### per-country copies; the value is empty on every other vhost.
  fastcgi_cache_key "$scheme$is_bot$device$host$request_method$key_uri$cache_uid$http_x_forwarded_proto$sent_http_x_local_proto$cookie_respimg$http_origin<?php print $boa_geo_key_part; ?>";
  fastcgi_cache_valid 200 10s;
  fastcgi_cache_valid 301 302 403 404 1s;
  fastcgi_cache_valid any 1s;
  fastcgi_cache_lock on;
  ### A new URL's first render holds the lock; the others wait for its
  ### cached copy rather than all reaching PHP once 5 s have passed.
  fastcgi_cache_lock_timeout 30s;
  fastcgi_ignore_headers Cache-Control Expires Vary;
  fastcgi_pass_header Set-Cookie;
  fastcgi_pass_header X-Accel-Expires;
  fastcgi_pass_header X-Accel-Redirect;
  ###
  ### A response that sends X-Force-Nocache (YES; any value but 0) is not
  ### stored. The test belongs here: fastcgi_no_cache is read once the
  ### response headers exist, while an if in the location runs before them.
  ###
  fastcgi_no_cache $cookie_NoCacheID $http_authorization $nocache $upstream_http_x_force_nocache;
  fastcgi_cache_bypass $cookie_NoCacheID $http_authorization $nocache;
  ### No http_500: a 5xx is cached for 1s and refreshed every window (the error
  ### microcache); served stale it replayed the first 500 for as long as the
  ### upstream kept failing. PHP down or slow still gets the last good copy.
  fastcgi_cache_use_stale error invalid_header timeout updating;
}

###
### Send other known php requests/files to php-fpm without any caching.
###
location ~* ^/(?:core/)?(?:boost_stats|rtoc|js)\.php$ {
  limit_conn limreq 88;
  if ( $is_bot ) {
    return 404;
  }
  access_log off;
  log_not_found off;
  try_files $uri =404; ### check for existence of php file first
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Allow access to /update.php, and to Backdrop /core/update.php, only for
### logged in admin user.
###
location ~ (?:^/update.php)|(?:^/core/update.php) {
  error_page 418 = @allowupdate;
  if ( $cache_uid ) {
    return 418;
  }
  return 404;
}

###
### Allow access to /authorize.php only for logged in admin user.
###
location ~ ^/authorize.php {
  error_page 418 = @allowauthorize;
  if ( $cache_uid ) {
    return 418;
  }
  return 404;
}

###
### Internal location for /update.php restricted access.
###
location @allowupdate {
  fastcgi_split_path_info ^(.+\.php)(/.+)$;
  fastcgi_index update.php;
  fastcgi_param SCRIPT_FILENAME $document_root$fastcgi_script_name;
  fastcgi_intercept_errors on;
  include fastcgi_params;
  fastcgi_param db_type   $boa_db_type;
  fastcgi_param db_name   $boa_db_name;
  fastcgi_param db_user   $boa_db_user;
  fastcgi_param db_passwd $boa_db_passwd;
  fastcgi_param db_host   $boa_db_host;
  fastcgi_param db_port   $boa_db_port;
  fastcgi_param db_creds_urlencoded $boa_db_creds_urlencoded;
  fastcgi_param HTTP_HOST $host;
  fastcgi_param REQUEST_SCHEME $scheme;
  limit_conn limreq 8;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Internal location for /authorize.php and restricted access.
###
location @allowauthorize {
  fastcgi_split_path_info ^(.+\.php)(/.+)$;
  fastcgi_index authorize.php;
  fastcgi_param SCRIPT_FILENAME $document_root$fastcgi_script_name;
  fastcgi_intercept_errors on;
  include fastcgi_params;
  fastcgi_param db_type   $boa_db_type;
  fastcgi_param db_name   $boa_db_name;
  fastcgi_param db_user   $boa_db_user;
  fastcgi_param db_passwd $boa_db_passwd;
  fastcgi_param db_host   $boa_db_host;
  fastcgi_param db_port   $boa_db_port;
  fastcgi_param db_creds_urlencoded $boa_db_creds_urlencoded;
  fastcgi_param HTTP_HOST $host;
  fastcgi_param REQUEST_SCHEME $scheme;
  limit_conn limreq 8;
<?php if ($satellite_mode == 'boa'): ?>
  fastcgi_pass unix:/run/$user_socket.fpm.socket;
<?php elseif ($phpfpm_mode == 'port'): ?>
  fastcgi_pass 127.0.0.1:9000;
<?php else: ?>
  fastcgi_pass unix:<?php print $phpfpm_socket_path; ?>;
<?php endif; ?>
}

###
### Deny access to any not listed above php files with 404 error.
###
location ~* ^.+\.php$ {
  return 404;
}

#######################################################
###  nginx.conf site level extended vhost include end
#######################################################
