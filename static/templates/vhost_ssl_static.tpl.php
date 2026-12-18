<?php
/**
 * @file
 * nginx vhost template for a static copy (https, then the http vhost
 * through the include at the end, the structure of the shared
 * vhost_ssl.tpl.php and of the Grav pair).
 *
 * See vhost_static.tpl.php. The body of the main server block is
 * static_guards.tpl.php.
 */
$static_site = "{$this->root}/sites/{$this->uri}";
$static_meta = function_exists('_provision_static_meta_read') ? _provision_static_meta_read($static_site) : array();
$static_promoted = !empty($static_meta['promoted']);
$static_policy = (!$static_promoted && !empty($static_meta['source_uri'])) ? $static_meta['source_uri'] : $this->uri;
$static_policy = preg_match('/^[a-z0-9][a-z0-9.-]*$/D', $static_policy) ? $static_policy : $this->uri;
?>
<?php if ($this->ssl_enabled && $this->ssl_key) : ?>

<?php
$satellite_mode = d('@server_master')->satellite_mode;
if (!$satellite_mode) {
  $satellite_mode = drush_get_option('satellite_mode');
}
if (!$satellite_mode && $server->satellite_mode) {
  $satellite_mode = $server->satellite_mode;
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

$aegir_root = d('@server_master')->aegir_root;
$ssl_args = "ssl";
$ssl_listen_ipv4 = "*";
?>

<?php if ($this->redirection): ?>
<?php
$redirect_names = array();
$main_redirected = FALSE;
foreach ($this->aliases as $alias_url) {
  if (!preg_match("/\.(?:nodns|dev|devel)\./", $alias_url)) {
    if ($alias_url == $this->redirection) {
      $redirect_names[] = str_replace('/', '.', $this->uri);
      $main_redirected = TRUE;
    }
    else {
      $redirect_names[] = str_replace('/', '.', $alias_url);
    }
  }
}
if (!$main_redirected && $this->redirection != $this->uri) {
  $redirect_names[] = str_replace('/', '.', $this->uri);
}
?>
<?php foreach (array_unique($redirect_names) as $redirect_name): ?>
server {
  listen  <?php print "{$ssl_listen_ipv4}:{$http_ssl_port} {$ssl_args}"; ?>;
<?php if ($nginx_has_http3): ?>
  listen  <?php print "{$ssl_listen_ipv4}:{$http_ssl_port} quic"; ?>;
  http3 on;
  http3_hq on;
<?php endif; ?>
<?php if ($nginx_has_http2): ?>
  http2 on;
<?php endif; ?>
  server_name  <?php print $redirect_name; ?>;
  ssl_certificate_key <?php print $ssl_cert_key; ?>;
<?php if (!empty($ssl_chain_cert)) : ?>
  ssl_certificate     <?php print $ssl_chain_cert; ?>;
<?php else: ?>
  ssl_certificate     <?php print $ssl_cert; ?>;
<?php endif; ?>
<?php if ($nginx_has_ktls): ?>
  ssl_conf_command Options KTLS;
  ssl_conf_command NumTickets 0;
<?php endif; ?>
  location ^~ /.well-known/acme-challenge {
    allow all;
    alias <?php print $aegir_root; ?>/tools/le/.acme-challenges;
    try_files $uri 404;
  }
  access_log off;
  log_not_found off;
  return 301 $scheme://<?php print $this->redirection; ?>$request_uri;
}
<?php endforeach; ?>
<?php endif; ?>

server {
  listen  <?php print "{$ssl_listen_ipv4}:{$http_ssl_port} {$ssl_args}"; ?>;
<?php if ($nginx_has_http3): ?>
  listen  <?php print "{$ssl_listen_ipv4}:{$http_ssl_port} quic"; ?>;
  http3 on;
  http3_hq on;
<?php endif; ?>
<?php if ($nginx_has_http2): ?>
  http2 on;
<?php endif; ?>
  server_name  <?php
    if ($this->redirection) {
      print str_replace('/', '.', $this->redirection);
    }
    else {
      print $this->uri;
    }
    if (is_array($this->aliases)) {
      foreach ($this->aliases as $alias_url) {
        if (trim($alias_url) && preg_match("/\.(?:dev|devel)\./", $alias_url)) {
          print " " . str_replace('/', '.', $alias_url);
        }
      }
    }
    if (!$this->redirection && is_array($this->aliases)) {
      foreach ($this->aliases as $alias_url) {
        if (trim($alias_url) && !preg_match("/\.(?:nodns|dev|devel)\./", $alias_url)) {
          print " " . str_replace('/', '.', $alias_url);
        }
      }
    } ?>;
  ssl_certificate_key <?php print $ssl_cert_key; ?>;
<?php if (!empty($ssl_chain_cert)) : ?>
  ssl_certificate     <?php print $ssl_chain_cert; ?>;
<?php else: ?>
  ssl_certificate     <?php print $ssl_cert; ?>;
<?php endif; ?>
<?php if ($nginx_has_ktls): ?>
  ssl_conf_command Options KTLS;
  ssl_conf_command NumTickets 0;
<?php endif; ?>
  <?php print $extra_config; ?>
  include  <?php print $server->include_path; ?>/ip_access/<?php print $static_policy; ?>.conf*;
  set $ai_train_allow 0;
  set $ai_evasive_allow 0;
  include  <?php print $server->include_path; ?>/ai_policy/<?php print $static_policy; ?>.conf*;
<?php include(PROVISION_STATIC_DIR . '/templates/static_guards.tpl.php'); ?>
}

<?php endif; ?>

<?php
  // The http vhost too. This body is eval()'d, so __FILE__ is no use here.
  include(PROVISION_STATIC_DIR . '/templates/vhost_static.tpl.php');
?>
