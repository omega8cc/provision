<?php
/**
 * @file
 * The body of a static copy's main server block, shared by
 * vhost_static.tpl.php and vhost_ssl_static.tpl.php (scope carries $this,
 * $static_site, $static_promoted and $static_policy from the including
 * template).
 *
 * nginx serves files only: no fastcgi_pass anywhere, .php and dot files
 * answer 404, no link is followed (disable_symlinks on; only "on" holds,
 * since the account's user owns both a link and the copy). A write of any
 * kind answers 405 with the archive page, the search path answers with the
 * archive page, a missing address with the site's own "not found" page.
 *
 * The guard chain is the CMS-agnostic part of a Drupal vhost's
 * (vhost_include.tpl.php), restated in its order so the copy keeps the
 * site's policy the day it takes the site's name. Every variable it reads is
 * declared at http scope by the master server render, except the crawler
 * fleet map, which renders only when BOA's zones file declares it. The guards
 * that protect only PHP (the content and AMP chains, the search and flag
 * referer rules) have nothing to protect here and are left out. A guard
 * added to the Drupal chain must be added here too: a parity test of the
 * two texts fails until it is.
 */
if (!isset($static_zones_body)) {
  $static_zones_body = @is_file('/etc/nginx/conf.d/limit-req-zones-boa.conf')
    ? (string) @file_get_contents('/etc/nginx/conf.d/limit-req-zones-boa.conf')
    : '';
}
$static_script_user = d('@server_master')->script_user;
if (!$static_script_user) {
  $static_script_user = drush_get_option('script_user');
}
$static_aegir_root = d('@server_master')->aegir_root;
?>
  ### Static copy: nginx serves its files and nothing else.
  root  <?php print $static_site; ?>/html;
  disable_symlinks on;
  charset utf-8;

  # Billing suspend parity.
  if (-f /data/conf/suspended/<?php print $static_script_user; ?>.pid) { return 503; }

  ###
  ### The guard chain, restated from the Drupal vhost's
  ### (Inc/vhost_include.tpl.php) line for line between the two marks below;
  ### the statements that guard only PHP (the content, AMP and referer
  ### chains, the form RCE rule) are left out. A parity test compares
  ### the two texts and fails on any other difference.
  ###
  # guard chain begin
  set $boa_fold "$is_node_chain:$is_lang_chain";
  if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
    return 404;
  }

  if ($is_static_chain) {
    return 444;
  }

  if ($is_banned) {
    return 444;
  }

<?php if (strpos($static_zones_body, 'map $boa_fleet_uaid $boa_fleet_block {') !== FALSE): ?>
  if ($boa_fleet_block) {
    return 429;
  }
<?php endif; ?>

  if ( $args ~* "=PHP[A-Z0-9]{8}-" ) {
    return 404;
  }

  set $boa_fold "$is_secret_path:$is_cms_probe:$is_ai_forged";
  if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
    return 444;
  }

  set $ai_train_block $is_ai_training;
  if ($ai_train_allow) {
    set $ai_train_block '';
  }
  if ($ai_train_block) {
    return 444;
  }

  set $ai_evasive_block $is_ai_evasive;
  if ($ai_evasive_allow) {
    set $ai_evasive_block '';
  }

  set $boa_fold "$ai_evasive_block:$is_crawler:$is_botnet";
  if ( $boa_fold ~ "(?:^|:)(?:[^0:]|0[^:])" ) {
    return 444;
  }

  include /data/conf/nginx_high_load.con[f];

  set $boa_fold "$request_method:$is_denied:$ua_denied:$tls_on_plain";
  if ( $boa_fold ~ "^(?!(?:GET|HEAD|POST|PUT|PATCH|DELETE|OPTIONS):)|:(?:[^0:]|0[^:])" ) {
    return 444;
  }
  # guard chain end

  # Any location with an add_header of its own cancels these: such a
  # location restates them.
  add_header X-Content-Type-Options "nosniff";
  add_header X-Frame-Options "SAMEORIGIN" always;
<?php if (!$static_promoted): ?>
  # The temporary name is no address for search engines.
  add_header X-Robots-Tag "noindex, nofollow" always;
<?php endif; ?>

  # A write of any kind gets the archive page. error_page turns the
  # request into a GET for its own redirect, so the page itself is served.
  error_page 405 /__boa_static_archive;
  error_page 404 /__boa_static_404;
  if ( $request_method !~ ^(?:GET|HEAD)$ ) {
    return 405;
  }

  set $boa_visitor_scheme $scheme;
  if ($http_x_forwarded_proto = "https") {
    set $boa_visitor_scheme "https";
  }

  include  <?php print $static_aegir_root; ?>/config/server_master/nginx/post.d/nginx_force_include*;

  limit_conn limreq 88;
  limit_conn_status 503;
  expires 1d;

  # The pager value reaches a file name only as digits.
  set $static_page_file "index.html";
  if ( $args ~ "^page=([0-9]{1,6})$" ) {
    set $static_page_file "index.page-$1.html";
  }

  location = /__boa_static_archive {
    internal;
    default_type text/html;
    alias <?php print $static_site; ?>/pages/archive.html;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header X-Robots-Tag "noindex" always;
    expires off;
  }
  location = /__boa_static_404 {
    internal;
    default_type text/html;
    alias <?php print $static_site; ?>/pages/404.html;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header X-Robots-Tag "noindex" always;
    expires off;
  }

  # Dot files, except ACME and the rest of /.well-known/.
  location ~ /\.(?!well-known(?:/|$)) { return 404; }
  location ~* \.(?:php[0-9]?|phtml|phar)(?:/|$) { return 404; }

  # The search path, with or without a language prefix (quoted: nginx reads
  # a bare { in a regex as the start of a block).
  location ~* "^/(?:[a-z]{2}(?:-[a-z]{2,4})?/)?search(?:/|$)" {
    rewrite ^ /__boa_static_archive last;
  }

<?php if ($static_promoted): ?>
  # The site's own robots and llms files, per name where an alias had its
  # own.
  location = /robots.txt { access_log off; try_files /$host.robots.txt /robots.txt =404; }
  location = /llms.txt { try_files /$host.llms.txt /llms.txt =404; }
  location = /llms-full.txt { try_files /$host.llms-full.txt /llms-full.txt =404; }
<?php else: ?>
  location = /robots.txt {
    access_log off;
    default_type text/plain;
    add_header X-Content-Type-Options "nosniff";
    add_header X-Frame-Options "SAMEORIGIN" always;
    add_header X-Robots-Tag "noindex, nofollow" always;
    return 200 "User-agent: *\nDisallow: /\n";
  }
<?php endif; ?>

  location / {
    try_files $uri/$static_page_file $uri $uri/index.xml $uri/index.json $uri/index.txt =404;
  }

  include  <?php print $static_aegir_root; ?>/config/server_master/nginx/post.d/nginx_vhost_include*;
