<?php
/**
 * @file
 * nginx vhost template for a static copy (http).
 *
 * Selected via hook_provision_config_load_templates() when the platform is a
 * static copies platform. Around the content it keeps what a hosted site's
 * vhost has: the server names, the alias redirect blocks and the ACME
 * challenge location, the HTTP basic authentication through $extra_config,
 * the per-site address restrictions and AI policy. The body of the main
 * server block is static_guards.tpl.php, shared with the https template.
 *
 * At its temporary name the copy keeps the policy of the site it was made
 * from: the ip_access and ai_policy files of that site's name. Once it has
 * taken that name the two are the same.
 */
$static_site = "{$this->root}/sites/{$this->uri}";
$static_meta = function_exists('_provision_static_meta_read') ? _provision_static_meta_read($static_site) : array();
$static_promoted = !empty($static_meta['promoted']);
$static_policy = (!$static_promoted && !empty($static_meta['source_uri'])) ? $static_meta['source_uri'] : $this->uri;
$static_policy = preg_match('/^[a-z0-9][a-z0-9.-]*$/D', $static_policy) ? $static_policy : $this->uri;
$aegir_root = d('@server_master')->aegir_root;
$satellite_mode = d('@server_master')->satellite_mode;

if ($this->redirection) {
  // Redirect all aliases to the main url in separate server blocks.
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
  foreach (array_unique($redirect_names) as $redirect_name) {
    print "\n";
    print "# alias redirection virtual host\n";
    print "server {\n";
    print "  listen  *:{$http_port};\n";
    print "  server_name  {$redirect_name};\n";
    print "  access_log off;\n";
    print "  log_not_found off;\n";
    if ($satellite_mode == 'boa') {
      print "  location ^~ /.well-known/acme-challenge {\n";
      print "    allow all;\n";
      print "    alias {$aegir_root}/tools/le/.acme-challenges;\n";
      print "    try_files \$uri 404;\n";
      print "  }\n";
    }
    print "  set \$boa_visitor_scheme \$scheme;\n";
    print "  if (\$http_x_forwarded_proto = \"https\") {\n";
    print "    set \$boa_visitor_scheme \"https\";\n";
    print "  }\n";
    print "  return 301 \$boa_visitor_scheme://{$this->redirection}\$request_uri;\n";
    print "}\n";
  }
}
?>

server {
  listen  *:<?php print $http_port; ?>;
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
        if (trim($alias_url) && !preg_match("/\.(?:dev|devel)\./", $alias_url)) {
          print " " . str_replace('/', '.', $alias_url);
        }
      }
    } ?>;
  <?php print $extra_config; ?>
<?php
// hosting_le's vhost hook puts the challenge location into $extra_config:
// a second one in this server block fails nginx -t for the whole box.
$static_acme_own = $satellite_mode == 'boa'
  && strpos((string) $extra_config, '/.well-known/acme-challenge') === FALSE;
if ($ssl_redirection) {
  print "  access_log off;\n";
  print "  log_not_found off;\n";
  if ($static_acme_own) {
    print "  location ^~ /.well-known/acme-challenge {\n";
    print "    allow all;\n";
    print "    alias {$aegir_root}/tools/le/.acme-challenges;\n";
    print "    try_files \$uri 404;\n";
    print "  }\n";
  }
  $static_target = $this->redirection ? $this->redirection : '$host';
  print "\n  return 301 https://{$static_target}\$request_uri;\n";
  print "}\n";
  return;
}

print "  include  " . $server->include_path . "/ip_access/{$static_policy}.conf*;\n";
print "  set \$ai_train_allow 0;\n";
print "  set \$ai_evasive_allow 0;\n";
print "  include  " . $server->include_path . "/ai_policy/{$static_policy}.conf*;\n";

include(PROVISION_STATIC_DIR . '/templates/static_guards.tpl.php');
?>
}
