<?php
/**
 * @file
 * Provides the Provision_Config_Drupal_Settings class.
 */

class Provision_Config_Drupal_Settings extends Provision_Config {
  public $template = 'provision_drupal_settings_7.tpl.php';
  public $description = 'Drupal settings.php file';
  public $creds = array();
  // The CA a remote database server's certificate is checked against, or
  // FALSE (provision_db_tls_ca()).
  public $db_tls_ca = FALSE;
  protected $mode = 0440;

  function filename() {
    return $this->site_path . '/settings.php';
  }

  function process() {
    // A major with no arm falls through to the class default, the Drupal 7
    // template: a settings.php that site cannot boot from, written by a task
    // that succeeds. Every supported major needs its own arm.
    if (drush_drupal_major_version() == 12) {
      $this->template = 'provision_drupal_settings_12.tpl.php';
      $this->data['db_type'] = ($this->data['db_type'] == 'mysqli') ? 'mysql' : $this->data['db_type'];
      $this->data['utf8mb4_is_configurable'] = TRUE;
      $this->data['utf8mb4_is_supported'] = $this->db_server->utf8mb4_is_supported;
      $drupal_root = drush_get_context('DRUSH_DRUPAL_ROOT');
      require_once $drupal_root . '/core/lib/Drupal/Component/Utility/Crypt.php';
      $this->data['drupal_hash_salt_var'] = $this->hash_salt();
      $this->data['maintenance_var_new'] = TRUE;
    }
    elseif (drush_drupal_major_version() == 11) {
      $this->template = 'provision_drupal_settings_11.tpl.php';
      $this->data['db_type'] = ($this->data['db_type'] == 'mysqli') ? 'mysql' : $this->data['db_type'];
      $this->data['utf8mb4_is_configurable'] = TRUE;
      $this->data['utf8mb4_is_supported'] = $this->db_server->utf8mb4_is_supported;
      $drupal_root = drush_get_context('DRUSH_DRUPAL_ROOT');
      require_once $drupal_root . '/core/lib/Drupal/Component/Utility/Crypt.php';
      $this->data['drupal_hash_salt_var'] = $this->hash_salt();
      $this->data['maintenance_var_new'] = TRUE;
    }
    elseif (drush_drupal_major_version() == 10) {
      $this->template = 'provision_drupal_settings_10.tpl.php';
      $this->data['db_type'] = ($this->data['db_type'] == 'mysqli') ? 'mysql' : $this->data['db_type'];
      $this->data['utf8mb4_is_configurable'] = TRUE;
      $this->data['utf8mb4_is_supported'] = $this->db_server->utf8mb4_is_supported;
      $drupal_root = drush_get_context('DRUSH_DRUPAL_ROOT');
      require_once $drupal_root . '/core/lib/Drupal/Component/Utility/Crypt.php';
      $this->data['drupal_hash_salt_var'] = $this->hash_salt();
      $this->data['maintenance_var_new'] = TRUE;
    }
    elseif (drush_drupal_major_version() == 9) {
      $this->template = 'provision_drupal_settings_9.tpl.php';
      $this->data['db_type'] = ($this->data['db_type'] == 'mysqli') ? 'mysql' : $this->data['db_type'];
      $this->data['utf8mb4_is_configurable'] = TRUE;
      $this->data['utf8mb4_is_supported'] = $this->db_server->utf8mb4_is_supported;
      $drupal_root = drush_get_context('DRUSH_DRUPAL_ROOT');
      require_once $drupal_root . '/core/lib/Drupal/Component/Utility/Crypt.php';
      $this->data['drupal_hash_salt_var'] = $this->hash_salt();
      $this->data['maintenance_var_new'] = TRUE;
    }
    elseif (drush_drupal_major_version() == 8) {
      $this->template = 'provision_drupal_settings_8.tpl.php';
      $this->data['db_type'] = ($this->data['db_type'] == 'mysqli') ? 'mysql' : $this->data['db_type'];
      $this->data['utf8mb4_is_configurable'] = TRUE;
      $this->data['utf8mb4_is_supported'] = $this->db_server->utf8mb4_is_supported;
      $drupal_root = drush_get_context('DRUSH_DRUPAL_ROOT');
      require_once $drupal_root . '/core/lib/Drupal/Component/Utility/Crypt.php';
      $this->data['drupal_hash_salt_var'] = $this->hash_salt();
      $this->data['maintenance_var_new'] = TRUE;
    }
    elseif (drush_drupal_major_version() == 7) {
      $this->template = 'provision_drupal_settings_7.tpl.php';
      $this->data['db_type'] = ($this->data['db_type'] == 'mysqli') ? 'mysql' : $this->data['db_type'];
      $this->data['utf8mb4_is_configurable'] = version_compare(drush_drupal_version(), '7.50', '>=');
      $this->data['utf8mb4_is_supported'] = $this->db_server->utf8mb4_is_supported;
      $this->data['maintenance_var_new'] = TRUE;
    }
    elseif (drush_drupal_major_version() <= 6) {
      $this->template = 'provision_drupal_settings_6.tpl.php';
      $this->data['maintenance_var_new'] = FALSE;
    }

    $this->version = provision_version();
    $this->api_version = provision_api_version();
    $this->cloaked = drush_get_option('provision_db_cloaking', $this->context->service('http')->cloaked_db_creds());

    if (provision_hosting_feature_enabled('subdirs')) {
      $this->data['subdirs_support_enabled'] = TRUE;
    }
    else {
      $this->data['subdirs_support_enabled'] = drush_get_option('subdirs_support');
    }

    foreach (array('db_type', 'db_user', 'db_passwd', 'db_host', 'db_name', 'db_port') as $key) {
      $this->creds[$key] = urldecode($this->data[$key]);
    }
    $this->db_tls_ca = function_exists('provision_db_tls_ca') ? provision_db_tls_ca($this->creds['db_host']) : FALSE;

    $this->data['extra_config'] = "# Extra configuration from modules:\n";
    $this->data['extra_config'] .= join("\n", drush_command_invoke_all('provision_drupal_config', d()->uri, $this->data));

    // Two groups own a site directory on BOA and they must never be merged:
    // web_group (www-data) is the FPM read and write path -- settings.php,
    // local.settings.php, files/, private/ -- while everything else in the
    // tree, drushrc.php included, carries the account's own group (the
    // per-instance group once the instance is converted, the box-wide 'users'
    // before that) so the pool identity can never read the site credentials.
    //
    // write() gives the file this group, or the shared web group where the
    // file really lies outside the account's tree (provision_path_web_group()).
    $this->group = $this->platform->server->web_group;

    // Add a handy variable indicating if the site is being backed up, we can
    // then react to this and change any settings we don't want backed up.
    $backup_file = drush_get_option('backup_file');
    $this->backup_in_progress = !empty($backup_file);

    // local.settings.php: a blank one when no name is there and the option
    // asks for it, then its group and mode, where the site dir really is
    // (Provision_Config::_local_settings_here()); by path only where the
    // site dir's place rule is not loaded.
    if (function_exists('_provision_drupal_store_place')) {
      $this->_local_settings_here('Drupal local.settings.php file');
    }
    else {
      // Create a blank local.settings.php file if not exists and option calls for this.
      $local_settings = $this->site_path . '/local.settings.php';
      $local_settings_blank = "<?php # local settings.php \n";
      $local_description = 'Drupal local.settings.php file';
      if (!provision_file()->exists($local_settings)->status() &&
          drush_get_option('provision_create_local_settings_file', TRUE)) {
        provision_file()->file_put_contents($local_settings, $local_settings_blank)
          ->succeed('Generated blank ' . $local_description)
          ->fail('Could not generate ' . $local_description);
      }

      // Set permissions on local.settings.php, if it exists: the group where it
      // really is, as for settings.php (Provision_Config::write()), decided
      // for the place it lands on.
      if (provision_file()->exists($local_settings)->status()) {
        provision_path_web_group_chgrp($local_settings, $this->group)
          ->succeed('Changed group ownership of <code>@path</code> to @gid')
          ->fail('Could not change group ownership of <code>@path</code> to @gid');
        provision_file()->chmod($local_settings, $this->mode | 0440)
          ->succeed('Changed permissions of <code>@path</code> to @perm')
          ->fail('Could not change permissions of <code>@path</code> to @perm');
      }
    }
  }

  /**
   * The salt for the settings.php about to be written (Drupal 8 and newer).
   *
   * The one the site has is kept (see _provision_settings_hash_salt_read());
   * a site without a usable one gets a new salt. A clone is a new site: its
   * deploy is told to draw a new salt, which it does on its first write, and
   * every later write keeps that one. The caller has loaded Drupal's Crypt.
   */
  function hash_salt() {
    static $drawn = array();
    $file = $this->filename();
    $fresh = drush_get_option('provision_fresh_hash_salt', FALSE) && empty($drawn[$file]);
    if (!$fresh) {
      $existing = _provision_settings_hash_salt_read($file);
      if ($existing !== '') {
        return $existing;
      }
    }
    $drawn[$file] = TRUE;
    return Drupal\Component\Utility\Crypt::randomBytesBase64(55);
  }
}
