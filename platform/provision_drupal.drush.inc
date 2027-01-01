<?php
/**
 * @file
 * Drupal specific functions for the provisioning framework.
 *
 * This module is responsible for the creation and maintenance of the drupal settings.php file, the sites directory structure
 * and all the install api code.
 */

function provision_drupal_drush_help($section) {
  switch ($section) {
    case 'error:PROVISION_CONFIG_NOT_VALID' :
      return dt('Config file could not be loaded.');
    case 'error:PROVISION_DRUPAL_SITE_INSTALLED' :
      return dt('Site has already been installed.');
    case 'error:PROVISION_DRUPAL_SITE_NOT_FOUND' :
      return dt('Site was not found.');
    case 'error:PROVISION_DRUPAL_INSTALL_FAILED' :
      return dt('Could not complete Drupal installation.');
    case 'error:PROVISION_DRUPAL_UPDATE_FAILED' :
      return dt('Could not complete Drupal update.');
    case 'error:PROVISION_BACKUP_PATH_NOT_FOUND' :
      return dt("Backup directory does not exist.");
    case 'error:PROVISION_DRUPAL_INSTALL_MISSING_REQUIREMENTS' :
      return dt("Could not meet the requirements for installing the drupal profile");
    case 'error:PROVISION_REQUIRES_URL' :
      return dt('You need to specify the URL argument for this command');
  }

}

function provision_drupal_drush_engine_drupal() {
  $engines = array();
  $engines['clear'] = array();
  $engines['cron_key'] = array();
  $engines['deploy'] = array();
  $engines['import'] = array();
  $engines['install'] = array();
  $engines['packages'] = array();
  $engines['verify'] = array();
  return $engines;
}


/**
 * Finalize the platform / site
 *
 * This will run only if there were no errors in any of the previous hooks,
 * and will allow us to cache the successful settings to the site.php/ drushrc.php
 * files for future runs.
 */
function provision_drupal_drush_exit() {
  $command = drush_get_command();
  $command = explode(" ", $command['command']);

  if (preg_match("/^provision-/", $command[0]) && drush_get_option('provision_save_config', TRUE)) {

    // Add platform root auto-discovery to avoid confusing
    // Composer based D8+ codebase root with Drupal real root.
    d()->root = provision_auto_fix_platform_root(d()->root);

    if (d()->type === 'site') {
      // The two permission branches below are Drupal-shaped end to end
      // (sites/all/{modules,themes,libraries}, local.settings.php,
      // civicrm.settings.php) and none of those paths exist on a foreign-CMS
      // platform, so every TXP/Grav site verify logged three chmod failures.
      // Guard the BRANCHES, never the whole exit hook: it also calls
      // provision_save_site_data() / provision_save_platform_data() below,
      // which write the drushrc.php files a foreign-CMS layer boots from.
      $foreign_cms = provision_platform_is_foreign_cms(d());
      if (!$foreign_cms && preg_match("/^provision-login-reset/", $command[0])) {
        // Make site and platform directories world writable temporarily,
        // until the next site verify, but only if apps module and
        // control file both exist.
        $ctrl_modules_apps = d()->root . '/sites/all/modules/apps-allow.info';
        if (provision_file()->exists($ctrl_modules_apps)->status()) {
          $profile = drush_get_option('profile');
          $site_modules_apps = d()->site_path . '/modules/apps/apps.module';
          $allp_modules_apps = d()->root . '/sites/all/modules/apps/apps.module';
          $dist_modules_apps = d()->root . '/profiles/' . $profile . '/modules/apps/apps.module';
          $dist_contrib_apps = d()->root . '/profiles/' . $profile . '/modules/contrib/apps/apps.module';
          if (provision_file()->exists($site_modules_apps)->status() ||
              provision_file()->exists($allp_modules_apps)->status() ||
              provision_file()->exists($dist_modules_apps)->status() ||
              provision_file()->exists($dist_contrib_apps)->status()) {
            provision_file()->chmod(d()->site_path, 0777)
              ->succeed('Changed permissions of <code>@path</code> to @perm')
              ->fail('Could not change permissions of <code>@path</code> to @perm');
            provision_file()->chmod(d()->root . '/sites/all/modules', 0777)
              ->succeed('Changed permissions of <code>@path</code> to @perm')
              ->fail('Could not change permissions of <code>@path</code> to @perm');
            provision_file()->chmod(d()->root . '/sites/all/themes', 0777)
              ->succeed('Changed permissions of <code>@path</code> to @perm')
              ->fail('Could not change permissions of <code>@path</code> to @perm');
            provision_file()->chmod(d()->root . '/sites/all/libraries', 0777)
              ->succeed('Changed permissions of <code>@path</code> to @perm')
              ->fail('Could not change permissions of <code>@path</code> to @perm');
            provision_file()->chmod(d()->root . '/sites/all', 0777)
              ->succeed('Changed permissions of <code>@path</code> to @perm')
              ->fail('Could not change permissions of <code>@path</code> to @perm');
          }
        }
        // Make local.settings.php file group writable temporarily,
        // until the next site verify, but only if control file exists.
        $ctrl_local_settings = d()->site_path . '/modules/local-allow.info';
        $local_settings = d()->site_path . '/local.settings.php';
        if (provision_file()->exists($ctrl_local_settings)->status() &&
            provision_file()->exists($local_settings)->status()) {
          provision_file()->chmod($local_settings, 0660)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
        }
        // Make civicrm.settings.php file group writable temporarily,
        // until the next site verify, but only if control file exists.
        $ctrl_local_settings = d()->site_path . '/modules/local-allow.info';
        $local_settings = d()->site_path . '/civicrm.settings.php';
        if (provision_file()->exists($ctrl_local_settings)->status() &&
            provision_file()->exists($local_settings)->status()) {
          provision_file()->chmod($local_settings, 0660)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
        }
      }
      elseif (!$foreign_cms && preg_match("/^provision-verify/", $command[0])) {
        // Revert site and platform directories permissions to default.
        provision_file()->chmod(d()->site_path, 0755)
          ->succeed('Changed permissions of <code>@path</code> to @perm')
          ->fail('Could not change permissions of <code>@path</code> to @perm');
        if (!provision_is_hostmaster_site()) {
          provision_file()->chmod(d()->root . '/sites/all/modules', 02775)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
          provision_file()->chmod(d()->root . '/sites/all/themes', 02775)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
          provision_file()->chmod(d()->root . '/sites/all/libraries', 02775)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
        }
        provision_file()->chmod(d()->root . '/sites/all', 0755)
          ->succeed('Changed permissions of <code>@path</code> to @perm')
          ->fail('Could not change permissions of <code>@path</code> to @perm');
        // Tenant composer codebases (~/static, D8+): core's composer scaffold,
        // run by the shell user, rewrites its files under sites/ and needs a
        // writable parent; keep the owner and the x-only bit for others
        // (omega8cc/boa#1936). Mirrors fix-drupal-platform-permissions.sh.
        $sites_perm = 0751;
        if (preg_match("/\/static\//", d()->root) &&
            provision_file()->exists(d()->root . '/core/lib/Drupal.php')->status()) {
          $sites_perm = 02771;
        }
        // The docroot is group-writable, so sites/ is a name a tenant can
        // plant as a symlink; chmod() would follow it. Never legitimate.
        if (!is_link(d()->root . '/sites')) {
          provision_file()->chmod(d()->root . '/sites', $sites_perm)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
        }
        // Revert local.settings.php permissions to default.
        $local_settings = d()->site_path . '/local.settings.php';
        if (provision_file()->exists($local_settings)->status()) {
          provision_file()->chmod($local_settings, 0440)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
        }
        // Revert civicrm.settings.php permissions to default.
        $local_settings = d()->site_path . '/civicrm.settings.php';
        if (provision_file()->exists($local_settings)->status()) {
          provision_file()->chmod($local_settings, 0640)
            ->succeed('Changed permissions of <code>@path</code> to @perm')
            ->fail('Could not change permissions of <code>@path</code> to @perm');
        }
        // Delete solr.php to avoid outdated leftovers on clone etc.
        // $solr_info = d()->site_path . '/solr.php';
        // if (provision_file()->exists($solr_info)->status()) {
        //   _provision_recursive_delete($solr_info);
        //   drush_log(dt('Existing solr.php removed: !solrinfo', array('!solrinfo' => $solr_info)), 'message');
        // }
      }
      if (drush_get_option('installed')) {
        // Don't generate the drushrc.php on provision-save/delete commands.
        if (!preg_match("/^provision-(save|delete)/", $command[0])) {
          provision_save_site_data();
        }
      }
    }
    elseif (d()->type === 'platform') {
      // Don't generate the drushrc.php on provision-save/delete/git-clone commands.
      // Avoiding running on git-clone is needed in order to let it work with makefiles in the git repo.
      // If this function runs, the platform directory is created, and drush make fails because the directory already exists.
      // @TODO: Determine what tasks should save platform data and only act on those.
      if (!preg_match("/^provision-(save|delete|git-clone)/", $command[0])) {
        provision_save_platform_data();
      }
    }
  }
}

/**
 * Test to see if the site settings.php exists
 *
 * @return
 *   If the file exists, return TRUE, else return FALSE.
 */
function _provision_drupal_site_exists() {
  return is_readable(d()->site_path . '/settings.php');
}

/**
 * This command does the actual installation in it's own thread,
 * so we can recover gracefully if things go really wrong.
 */
function drush_provision_drupal_provision_install_backend() {
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  drush_include_engine('drupal', 'install');
}

/**
 * Sync the current Drupal platform and, if applicable, site. Call after
 * finishing operations that affect the filesystem.
 *
 * @param boolean $override_slave_authority
 *    Overwrite e.g. the files directory on the slave.
 *    Useful when the master server has donw file operations, such as restoring a backup.
 */
function provision_drupal_push_site($override_slave_authority = FALSE) {

  provision_file()->create_dir(d()->server->http_platforms_path, dt("Platforms"), 0755);
  d()->server->sync(d()->server->http_platforms_path, array(
    'exclude' => d()->server->http_platforms_path . '/*',  // Make sure remote directory is created
  ));

  // Add platform root auto-discovery to avoid confusing
  // Composer based D8+ codebase root with Drupal real root.
  d()->root = provision_auto_fix_platform_root(d()->root);

  // Sync the platform
  $sync_path = d()->root;
  drush_command_invoke_all_ref('provision_platform_sync_path_alter', $sync_path);
  d()->service('http')->sync($sync_path, array('exclude-sites' => TRUE));

  if (d()->type === 'site') {
    // Check whether we're hosted on a cluster, in which case, the master is
    // authoritative.
    $cluster = d()->platform->web_server->http_service_type == 'cluster' ? TRUE : FALSE;
    $options = array();
    if ($override_slave_authority || $cluster) {
      $exclude = NULL;
    }
    else {
      $exclude = 'files/*' . PATH_SEPARATOR . 'private/*';
    }

    // Store the current exclude-path option
    $old_exclude = NULL;
    if(!is_null($exclude)) {
      $old_exclude = drush_get_option('exclude-paths');
      drush_set_option('exclude-paths', $exclude);
    }

    // Sync all filesystem changes to the remote server.
    d()->service('http')->sync(d()->site_path, $options);

    // Reset the exclude-path option
    if(!is_null($exclude)) {
      if(empty($old_exclude)) {
        drush_unset_option('exclude-paths');
      } else {
        drush_set_option('exclude-paths', $old_exclude);
      }
    }
  }
}

/**
 * Sync the current Drupal site BACK from a slave. Call before
 * running operations that need files where the slave is authoritative.
 *
 * E.g. before a backup is made.
 *
 * @param string $alias The site alias to work on, defaults to the current site.
 */
function provision_drupal_fetch_site($alias = NULL) {

  $site = d($alias);
  // synch filesystem changes back from the remote server.
  $site->service('http')->fetch($site->site_path . '/files/');
  $site->service('http')->fetch($site->site_path . '/private/');
  $site->service('http')->fetch($site->site_path . '/modules/');
  $site->service('http')->fetch($site->site_path . '/themes/');
  $site->service('http')->fetch($site->site_path . '/libraries/');
  // Questionable... who is authoritive?
  $site->service('http')->fetch($site->site_path . '/local.settings.php');
}

/**
 * Generate a settings file for the site.
 */
function _provision_drupal_create_settings_file() {
  // The gate that converts a de-typed platform judges the settings.php files
  // PHP-FPM may still be running, so it reads them before one is rewritten
  // (see _provision_lock_stock_sites()).
  _provision_lock_stock_sites_before_write(d()->root);
  $config = new Provision_Config_Drupal_Settings(d()->name, drush_get_context('site'));
  $config->write();
}

/**
 * Create the directories needed to host a drupal site
 *
 * Also maintains permissions on existing directories.
 *
 * @param $url
 *   The url of the site being invoked.
  */
function _provision_drupal_create_directories($url = NULL) {
  // Ensure that the stat cache is cleared, so that we have an up-to-date view of the filesystem.
  clearstatcache();
  if (is_null($url)) {
    if (d()->type == 'site') {
      $url = d()->uri;
    }
    else {
      $url = 'all';
    }
  }
  # those directories will be created and their modes changed
  $mkdir = array(
    "sites/$url"                 => 0755,
    # those should be writable by the aegir primary group to ease development
    "sites/$url/themes"          => 02775,
    "sites/$url/modules"         => 02775,
    "sites/$url/libraries"       => 02775, # http://drupal.org/node/496240
    "sites/$url/vendor"          => 02775, # https://github.com/omega8cc/boa/issues/385
  );

  $chgrp = array();
  $wide = $narrowed = array();
  // special case: platform. do not handle files dir
  if ($url != 'all') {
    $mkdir["sites/$url/files"]            = 02775;
    $chgrp["sites/$url/files"]            = d('@server_master')->web_group;

    $mkdir["sites/$url/files/tmp"]        = 02775;
    $chgrp["sites/$url/files/tmp"]        = d('@server_master')->web_group;

    $mkdir["sites/$url/files/images"]     = 02775;
    $chgrp["sites/$url/files/images"]     = d('@server_master')->web_group;

    $mkdir["sites/$url/files/pictures"]   = 02775;
    $chgrp["sites/$url/files/pictures"]   = d('@server_master')->web_group;

    $mkdir["sites/$url/files/css"]        = 02775;
    $chgrp["sites/$url/files/css"]        = d('@server_master')->web_group;

    $mkdir["sites/$url/files/js"]         = 02775;
    $chgrp["sites/$url/files/js"]         = d('@server_master')->web_group;

    $mkdir["sites/$url/files/advagg_css"] = 02775;
    $chgrp["sites/$url/files/advagg_css"] = d('@server_master')->web_group;

    $mkdir["sites/$url/files/advagg_js"]  = 02775;
    $chgrp["sites/$url/files/advagg_js"]  = d('@server_master')->web_group;

    $mkdir["sites/$url/files/ctools"]     = 02775;
    $chgrp["sites/$url/files/ctools"]     = d('@server_master')->web_group;

    $mkdir["sites/$url/files/imagecache"] = 02775;
    $chgrp["sites/$url/files/imagecache"] = d('@server_master')->web_group;

    $mkdir["sites/$url/files/locations"]  = 02775;
    $chgrp["sites/$url/files/locations"]  = d('@server_master')->web_group;

    $mkdir["sites/$url/files/xmlsitemap"] = 02775;
    $chgrp["sites/$url/files/xmlsitemap"] = d('@server_master')->web_group;

    $mkdir["sites/$url/files/deployment"] = 02775;
    $chgrp["sites/$url/files/deployment"] = d('@server_master')->web_group;

    // d7 support
    $mkdir["sites/$url/private"]          = 02775;
    $chgrp["sites/$url/private"]          = d('@server_master')->web_group;

    $mkdir["sites/$url/private/files"]    = 02775;
    $chgrp["sites/$url/private/files"]    = d('@server_master')->web_group;

    $mkdir["sites/$url/private/temp"]     = 02775;
    $chgrp["sites/$url/private/temp"]     = d('@server_master')->web_group;

    $mkdir["sites/$url/files/styles"]     = 02775;
    $chgrp["sites/$url/files/styles"]     = d('@server_master')->web_group;

    // backup_migrate support
    $mkdir["sites/$url/private/files/backup_migrate"] = 02775;
    $chgrp["sites/$url/private/files/backup_migrate"] = d('@server_master')->web_group;

    $mkdir["sites/$url/private/files/backup_migrate/manual"] = 02775;
    $chgrp["sites/$url/private/files/backup_migrate/manual"] = d('@server_master')->web_group;

    $mkdir["sites/$url/private/files/backup_migrate/scheduled"] = 02775;
    $chgrp["sites/$url/private/files/backup_migrate/scheduled"] = d('@server_master')->web_group;

    // feeds support
    $mkdir["sites/$url/files/feeds"] = 02775;
    $chgrp["sites/$url/files/feeds"] = d('@server_master')->web_group;

    $mkdir["sites/$url/private/files/feeds"] = 02775;
    $chgrp["sites/$url/private/files/feeds"] = d('@server_master')->web_group;

    // d8 support
    $mkdir["sites/$url/private/config"]   = 02775;
    $chgrp["sites/$url/private/config"]   = d('@server_master')->web_group;

    $mkdir["sites/$url/private/config/sync"] = 02775;
    $chgrp["sites/$url/private/config/sync"] = d('@server_master')->web_group;

    // civicrm support
    $mkdir["sites/$url/files/civicrm"] = 02775;
    $chgrp["sites/$url/files/civicrm"] = d('@server_master')->web_group;

    $mkdir["sites/$url/files/civicrm/ConfigAndLog"] = 02775;
    $chgrp["sites/$url/files/civicrm/ConfigAndLog"] = d('@server_master')->web_group;

    $mkdir["sites/$url/files/civicrm/custom"] = 02775;
    $chgrp["sites/$url/files/civicrm/custom"] = d('@server_master')->web_group;

    $mkdir["sites/$url/files/civicrm/dynamic"] = 02775;
    $chgrp["sites/$url/files/civicrm/dynamic"] = d('@server_master')->web_group;

    $mkdir["sites/$url/files/civicrm/persist"] = 02775;
    $chgrp["sites/$url/files/civicrm/persist"] = d('@server_master')->web_group;

    // Private files, and the CiviCRM stores nginx denies, keep no world bits
    // once the account runs in its own web group (BOA's wg-<account>): the
    // account's pools reach them through it, and nginx never serves them
    // directly. Which of them are narrowed is kept: one that really lies
    // outside the account's tree is widened back below.
    if (strpos((string) d('@server_master')->web_group, 'wg-') === 0) {
      $wide = $mkdir;
      $mkdir = _provision_drupal_web_group_private($mkdir);
      $narrowed = array_diff_assoc($mkdir, $wide);
    }
  }

  // These paths should not have recursive operations performed on them.
  $chmod_not_recursive = $chgrp_not_recursive = array(
    "sites/$url",
    "sites/$url/files",
    "sites/$url/files/advagg_css",
    "sites/$url/files/advagg_js",
    "sites/$url/files/civicrm",
    "sites/$url/files/civicrm/ConfigAndLog",
    "sites/$url/files/civicrm/custom",
    "sites/$url/files/civicrm/dynamic",
    "sites/$url/files/civicrm/persist",
    "sites/$url/files/css",
    "sites/$url/files/ctools",
    "sites/$url/files/deployment",
    "sites/$url/files/feeds",
    "sites/$url/files/imagecache",
    "sites/$url/files/images",
    "sites/$url/files/js",
    "sites/$url/files/locations",
    "sites/$url/files/pictures",
    "sites/$url/files/private",
    "sites/$url/files/styles",
    "sites/$url/files/tmp",
    "sites/$url/files/xmlsitemap",
    "sites/$url/libraries",
    "sites/$url/modules",
    "sites/$url/private",
    "sites/$url/private/config",
    "sites/$url/private/config/sync",
    "sites/$url/private/files",
    "sites/$url/private/files/backup_migrate",
    "sites/$url/private/files/backup_migrate/manual",
    "sites/$url/private/files/backup_migrate/scheduled",
    "sites/$url/private/files/feeds",
    "sites/$url/private/temp",
    "sites/$url/themes",
    "sites/$url/vendor"
  );

  // Allow other commands to add or alter the directories to be created,
  // chmod'd or chgrp'd.
  // TODO: Figure out a better way to do this.
  drush_command_invoke_all_ref('provision_drupal_create_directories_alter', $mkdir, $url);
  drush_command_invoke_all_ref('provision_drupal_chgrp_directories_alter', $chgrp, $url);
  drush_command_invoke_all_ref('provision_drupal_chgrp_not_recursive_alter', $chgrp_not_recursive, $url);
  drush_command_invoke_all_ref('provision_drupal_chmod_not_recursive_alter', $chmod_not_recursive, $url);

  // The account owns the names under sites/<uri>, and under sites/ on its
  // own codebases, so the site dir and any name below it can be a link:
  // judge once where each path of the site dir really is, and act only on
  // what is the site's own, there and nowhere else.
  $places = array();
  if ($url != 'all') {
    foreach (array_keys($mkdir + $chgrp) as $path) {
      $tidy = _provision_drupal_path_tidy($path);
      if ($tidy !== "sites/$url" && strpos($tidy, "sites/$url/") !== 0) {
        continue;
      }
      $place = _provision_drupal_store_place($path, "sites/$url");
      if ($place === FALSE) {
        unset($mkdir[$path], $chgrp[$path]);
      }
      else {
        $places[$path] = $place;
      }
    }
  }

  foreach ($mkdir as $path => $perm) {
    if (!is_dir($path)) {
      if (isset($places[$path])) {
        $made = provision_file()->mkdir_in($places[$path]['dir'], $places[$path]['rest'], $path);
      }
      else {
        $made = provision_file()->mkdir($path);
      }
      $made->succeed('Created <code>@path</code>')
        ->fail('Could not create <code>@path</code>', 'DRUSH_PERM_ERROR');
    }
  }
  // Each path takes its group where it really is (the place judged, as it
  // stands, or the path): one outside the account's tree keeps the shared
  // web group rather than the account's own (provision_path_web_group()).
  foreach ($chgrp as $path => $group) {
    if ($group !== FALSE) {
      $at = isset($places[$path]) ? _provision_drupal_place_path($places[$path]) : NULL;
      $group = ($at === NULL) ? provision_path_web_group($path, $group) : provision_path_web_group($at, $group, TRUE);
      if (!isset($places[$path])) {
        provision_file()->chgrp($path, $group, !in_array($path, $chgrp_not_recursive))
          ->succeed('Changed group ownership of <code>@path</code> to @gid')
          ->fail('Could not change group ownership <code>@path</code> to @gid');
      }
      elseif (!$places[$path]['link']) {
        // As chgrp(): a link itself is left alone.
        provision_file()->chgrp_in(_provision_drupal_place_path($places[$path]), $group, !in_array($path, $chgrp_not_recursive), $path)
          ->succeed('Changed group ownership of <code>@path</code> to @gid')
          ->fail('Could not change group ownership <code>@path</code> to @gid');
      }
    }
  }
  // Apply chmod AFTER chgrp because chgrp strips special permissions.
  foreach ($mkdir as $path => $perm) {
    if ($perm !== FALSE) {
      // A mode narrowed above only because the account runs in its own web
      // group stays wide where the path really lies outside the account's
      // tree, as the group it takes there does.
      if (isset($narrowed[$path]) && $perm === $narrowed[$path]) {
        $at = isset($places[$path]) ? _provision_drupal_place_path($places[$path]) : NULL;
        $wg = ($at === NULL) ? provision_path_web_group($path) : provision_path_web_group($at, NULL, TRUE);
        if (strpos((string) $wg, 'wg-') !== 0) {
          $perm = $wide[$path];
        }
      }
      // A folder the site's own web pool made (Drupal makes files/css again
      // as the pool user right after a cache rebuild removed it, on a site
      // with visitors): only its owner can change its mode, and its group
      // already writes it, so the chmod would only fail.
      if (_provision_drupal_web_made_dir(isset($places[$path]) ? _provision_drupal_place_path($places[$path]) : $path)) {
        drush_log(dt('Left <code>@path</code> as the site\'s web pool made it, writable to its group', array('@path' => $path)), 'info');
        continue;
      }
      if (isset($places[$path])) {
        $done = provision_file()->chmod_in(_provision_drupal_place_path($places[$path]), $perm, !in_array($path, $chmod_not_recursive), $path);
      }
      else {
        $done = provision_file()->chmod($path, $perm, !in_array($path, $chmod_not_recursive));
      }
      $done->succeed('Changed permissions of <code>@path</code> to @perm')
        ->fail('Could not change permissions <code>@path</code> to @perm');
    }
  }
}

/**
 * Whether a site folder is one the site's own web pool made.
 *
 * TRUE for a real directory (not a link) that the account's PHP-FPM pool user
 * owns, <account>.web or <account>.<NN>.web, and whose group holds read,
 * write and search: only its owner can change its mode, and the web server
 * that writes there already can.
 *
 * @param $path
 *   The physical path, absolute or relative to the working directory.
 *
 * @return
 *   TRUE or FALSE.
 */
function _provision_drupal_web_made_dir($path) {
  if (!is_string($path) || $path === '') {
    return FALSE;
  }
  clearstatcache(TRUE, $path);
  $st = @lstat($path);
  if (!is_array($st) || ($st['mode'] & 0170000) !== 0040000 || $st['uid'] === posix_geteuid()
    || ($st['mode'] & 0070) !== 0070) {
    return FALSE;
  }
  $me = provision_current_user();
  $pw = @posix_getpwuid($st['uid']);
  if (!is_string($me) || $me === '' || !is_array($pw) || !isset($pw['name']) || !is_string($pw['name'])) {
    return FALSE;
  }
  return (bool) preg_match('#^' . preg_quote($me, '#') . '(\.[0-9]{2})?\.web\z#', $pw['name']);
}

/**
 * The directories a site in its own web group keeps without world bits.
 *
 * Every private path, and the CiviCRM log and custom-field upload stores
 * under files/, which nginx denies (a case-insensitive prefix): each one
 * created at 02775 is narrowed to 02770.
 *
 * @param array $mkdir
 *   The directories to create, path => mode.
 *
 * @return array
 *   The same list with those modes narrowed.
 */
function _provision_drupal_web_group_private($mkdir) {
  foreach ($mkdir as $path => $perm) {
    if ($perm === 02775 && (preg_match('#/private(/|$)#', $path)
      || preg_match('#/files/civicrm/(configandlog|custom)[^/]*$#i', $path))) {
      $mkdir[$path] = 02770;
    }
  }
  return $mkdir;
}

/**
 * Where to act on a path of a site dir, or FALSE to leave it alone.
 *
 * FALSE when the path is not the site's own (see
 * _provision_drupal_site_place()); logs one warning per link it meets.
 *
 * @param $path
 *   The path, relative to the platform root (the working directory) or
 *   absolute.
 * @param $site_dir
 *   The site dir in the same form: sites/<uri>, or
 *   <platform root>/sites/<name>.
 *
 * @return
 *   FALSE, or the place _provision_drupal_site_place() judged.
 */
function _provision_drupal_store_place($path, $site_dir) {
  static $told = array();
  $place = _provision_drupal_site_place($path, $site_dir, d('@server_master')->aegir_root);
  $out = $place['out'];
  if ($out === FALSE) {
    return $place;
  }
  $key = $out['path'] . "\n" . $out['target'];
  if (empty($told[$key])) {
    $told[$key] = TRUE;
    if ($out['target'] === '') {
      drush_log(dt("STORE/SKIP @path cannot be resolved by PHP (too many links, or too long a path), so it cannot be checked against this account's own files store; left as it is, with everything below it", array('@path' => $out['path'])), 'warning');
    }
    else {
      drush_log(dt("STORE/SKIP @path resolves to @target, outside this account's own files store; left as it is, with everything below it", array('@path' => $out['path'], '@target' => $out['target'])), 'warning');
    }
  }
  return FALSE;
}

/**
 * Where a path of a site dir really is, judged once for the act on it.
 *
 * The account owns the names under sites/<uri>, and under sites/ on its own
 * codebases, so the site dir itself, files, private, the site's modules,
 * themes, libraries and vendor, and any name below them can be a link it
 * planted. The deepest part of the path that exists is resolved once: the
 * path is the site's own when that is where the path stands below the
 * platform root, no link on its way from sites/ down, or when it lies
 * strictly below this account's own files store
 * (_provision_drupal_in_own_store()). A path outside the site dir is the
 * site's own by the store rule only. The platform root counts as the site's
 * place only where it resolves inside the account's home or the trees BOA
 * shares between accounts (_provision_drupal_platform_root_ok()): a root a
 * link above it re-points elsewhere leaves the store rule alone to judge.
 *
 * The caller acts on the physical directory judged and nowhere else: it
 * enters it for real and makes what is missing below it by name (see
 * Provision_FileSystem::mkdir_in()), so a link put on the way after this
 * check is never followed.
 *
 * A link that resolves nowhere is left to the caller: mkdir, chgrp and chmod
 * cannot pass through it, and fail on it as before. A path the kernel
 * reaches but PHP's realpath() cannot resolve (it follows at most 32 links
 * where Linux follows 40, and gives up once a relative link body and its
 * directory reach MAXPATHLEN) cannot be judged, so it is not the site's own.
 *
 * @param $path
 *   The path, relative to the platform root (the working directory) or
 *   absolute.
 * @param $site_dir
 *   The site dir in the same form: sites/<uri>, or
 *   <platform root>/sites/<name>.
 * @param $aegir_root
 *   The account's home, /data/disk/<account> or /var/aegir.
 *
 * @return
 *   An array: 'out', FALSE when the path is the site's own or resolves
 *   nowhere, otherwise an array of 'path', the last link on the way, the one
 *   that leads out (or the deepest part that exists when no link does), and
 *   'target', where that resolves, or '' when PHP cannot resolve it; 'dir',
 *   the physical path of the deepest part that exists when the path is the
 *   site's own, else NULL; 'rest', the names below it still missing; 'link',
 *   TRUE when the whole path exists and is itself a link.
 */
function _provision_drupal_site_place($path, $site_dir, $aegir_root) {
  clearstatcache(TRUE);
  $path = _provision_drupal_path_tidy($path);
  $site_dir = _provision_drupal_path_tidy($site_dir);
  // The platform root: the working directory, or above an absolute site dir.
  $base = '.';
  $pre = '';
  if (strpos($site_dir, '/') === 0) {
    $cut = strrpos($site_dir, '/sites/');
    if ($cut === FALSE) {
      $cut = strrpos($site_dir, '/');
    }
    $base = ($cut === 0) ? '/' : substr($site_dir, 0, $cut);
    $pre = substr($site_dir, 0, $cut + 1);
  }
  // The names from sites/ down.
  $names = array();
  if ($site_dir !== '' && ($path === $site_dir || strpos($path, $site_dir . '/') === 0)) {
    $names = explode('/', substr($path, strlen($pre)));
    foreach ($names as $name) {
      if ($name === '' || $name === '.' || $name === '..') {
        $names = array();
        break;
      }
    }
  }
  $link = NULL;
  $last = NULL;
  $rest = array();
  if ($names) {
    $cur = '';
    foreach ($names as $i => $name) {
      $cur = ($i === 0) ? $pre . $name : $cur . '/' . $name;
      if (is_link($cur)) {
        $link = $cur;
      }
      elseif (!file_exists($cur)) {
        $rest = array_slice($names, $i);
        break;
      }
      $last = $cur;
    }
    if ($last === NULL) {
      $last = $base;
    }
  }
  else {
    $link = $path;
    $last = $path;
  }
  $target = realpath($last);
  if ($target === FALSE) {
    // file_exists() asks the kernel, as mkdir, chmod and the .htaccess
    // update will: a dangling link or a loop fails there too.
    if (!file_exists($last)) {
      return array('out' => FALSE, 'dir' => NULL, 'rest' => $rest, 'link' => ($names && !$rest && $link === $last));
    }
    return array('out' => array('path' => ($link === NULL) ? $last : $link, 'target' => ''), 'dir' => NULL, 'rest' => $rest, 'link' => FALSE);
  }
  // Where the deepest part stands with no link on its way: the platform
  // root as resolved, then the names. A root that resolves outside the
  // account's home and the shared trees stands for no place of the site.
  $root = realpath($base);
  $here = NULL;
  if ($names && $root !== FALSE && _provision_drupal_platform_root_ok($root, $aegir_root)) {
    $here = ($last === $base) ? $root : rtrim($root, '/') . '/' . substr($last, strlen($pre));
  }
  if ($target === $here || _provision_drupal_in_own_store($target, $aegir_root)) {
    return array('out' => FALSE, 'dir' => $target, 'rest' => $rest, 'link' => ($names && !$rest && $link === $last));
  }
  if ($link === NULL) {
    $link = $last;
  }
  // What lies past the last link is real, so that link is the one that leads
  // out: name it and where it leads, once for all the paths through it.
  $at = realpath($link);
  return array('out' => array('path' => $link, 'target' => ($at === FALSE) ? $target : $at), 'dir' => NULL, 'rest' => $rest, 'link' => FALSE);
}

/**
 * Give a just-extracted site's files and private trees to the web group, as
 * a deploy does before the site is swapped in.
 *
 * The backend user unpacks the archive, so every entry starts in its own
 * login group, which the web server cannot read. A private dir the archive
 * carried as a real dir is given over whole: what the web server writes
 * there is not only private/files, config and temp (a key pair in a
 * directory of its own, say). Where private is a link into the account's
 * own store, its three known trees are given over, as before.
 *
 * Each tree is judged first, the extracted dir as the site dir
 * (_provision_drupal_store_place()): one that leads out of the account's own
 * files store is left as it is, with a STORE/SKIP warning, and one that is
 * itself a link is left alone, as chgrp() leaves it. Each other tree is
 * walked from inside the directory judged, every directory below it entered
 * for real (Provision_FileSystem::chgrp_in()), and takes the group
 * provision_path_web_group() gives the directory judged, as it stands.
 *
 * @param $extract_path
 *   The extracted site dir, <platform root>/sites/<uri> or its .restore
 *   copy.
 */
function _provision_drupal_deploy_chgrp($extract_path) {
  $group = d('@server_master')->web_group;
  $trees = array(
    'files' => 'files',
    'private' => 'the private store',
    'private/files' => 'private files',
    'private/config' => 'config files',
    'private/temp' => 'temp files',
  );
  $places = array();
  foreach ($trees as $tree => $what) {
    $places[$tree] = _provision_drupal_store_place($extract_path . '/' . $tree, $extract_path);
  }
  $private = $places['private'];
  $whole = ($private !== FALSE && !$private['link'] && !$private['rest'] && $private['dir'] !== NULL);
  foreach ($trees as $tree => $what) {
    $place = $places[$tree];
    if ($place === FALSE || $place['link']) {
      continue;
    }
    // The whole private dir, or its three trees: never both.
    if ($tree === 'private' && !$whole) {
      continue;
    }
    if ($whole && strpos($tree, 'private/') === 0) {
      continue;
    }
    // A tree that is not there gets nothing, and fails as before.
    $dir = $place['rest'] ? NULL : $place['dir'];
    // Where it really lies outside the account's tree, the shared web group:
    // decided on the directory judged, as it stands.
    $wg = ($dir === NULL) ? provision_path_web_group($extract_path . '/' . $tree, $group) : provision_path_web_group($dir, $group, TRUE);
    provision_file()->chgrp_in($dir, $wg, TRUE, $extract_path . '/' . $tree)
      ->succeed('Changed group ownership of ' . $what . ' in <code>@path</code> to @gid')
      ->fail('Could not change group ownership of ' . $what . ' in <code>@path</code> to @gid');
  }
}

/**
 * Let a backup read what the account's users wrote closed into a site's stores.
 *
 * The web server writes as the account's web user and a shell user as itself,
 * and a file either makes 0600 (a key pair from a key generator, say), or a
 * directory made 0700 (a code checker's own temporary folder), is closed to
 * the backend user that packs the archive: tar fails on it, and with it the
 * Backup and the Clone, Restore and Migrate that start with a safety copy,
 * as does the store copy a renaming Migrate makes as the backend user. The
 * site permissions fixer, run as root through its sudo entry point, adds
 * group read to each such file and group read and search to each such
 * directory in the site's own files and private stores, where the owner is
 * one of the account's web or shell users and the group its web group or the
 * account's own, and changes nothing else: the writer's owner, group and
 * other bits stay, so the writer reads it as before and the backend user
 * reads it through the group, as it reads the rest of the store.
 *
 * Octopus accounts only, as the native files symlinking. Warn-not-fail:
 * without the fixer, or with one that predates the mode, the archive is
 * attempted as before and tar names what it could not read.
 */
function _provision_drupal_backup_read_preflight() {
  $aegir_root = d('@server_master')->aegir_root;
  if (empty($aegir_root) || strpos($aegir_root, '/data/disk/') !== 0) {
    return;
  }
  $fixer = '/usr/local/bin/fix-drupal-site-permissions.sh';
  if (!is_file($fixer)) {
    return;
  }
  $ok = drush_shell_exec('sudo --non-interactive ' . $fixer . ' --site-path=%s --backup-read', d()->site_path);
  $lines = array();
  foreach (drush_shell_exec_output() as $line) {
    if (trim($line) !== '') {
      $lines[] = trim($line);
    }
  }
  if ($ok) {
    drush_log(dt('BACKUP/READ @line', array('@line' => $lines ? end($lines) : 'done')), 'info');
  }
  else {
    drush_log(dt('BACKUP/READ the site permissions fixer did not open what was written closed (@line); the archive is attempted as it is', array('@line' => $lines ? reset($lines) : 'no output')), 'warning');
  }
}

/**
 * The physical path a judged place stands for (_provision_drupal_site_place()):
 * its deepest directory that existed, then the names made below it since.
 */
function _provision_drupal_place_path($place) {
  if ($place['dir'] === NULL || !$place['rest']) {
    return $place['dir'];
  }
  return $place['dir'] . '/' . implode('/', $place['rest']);
}

/**
 * A path in the one spelling the kernel walks: runs of slashes made one, and
 * every "." name and a trailing slash dropped, so "./sites/<uri>/files",
 * ".//sites/<uri>/files" and "sites/<uri>/./files/" all read
 * "sites/<uri>/files". A ".." name is kept: where it leads depends on the
 * links before it.
 */
function _provision_drupal_path_tidy($path) {
  $path = (string) $path;
  $names = array();
  foreach (explode('/', $path) as $name) {
    if ($name !== '' && $name !== '.') {
      $names[] = $name;
    }
  }
  return ((strpos($path, '/') === 0) ? '/' : '') . implode('/', $names);
}

/**
 * Whether a resolved path lies strictly below the account's own files store.
 *
 * The store is <aegir_root>/static/files/, or for an Octopus account its
 * store on attached storage, /mnt/<mount>/files/<account>/static/files/,
 * where no directory of the mount part is itself named files or static. A
 * name starting with a dot right below either store root is BOA's own
 * (.backups, .backup-exports, .archived), never a site's store. The same
 * rule as the store test of BOA's root-side site fixers.
 *
 * @param $res
 *   A path with every link resolved (realpath()).
 * @param $aegir_root
 *   The account's home, /data/disk/<account> or /var/aegir.
 */
function _provision_drupal_in_own_store($res, $aegir_root) {
  $disk = '/data/disk/';
  $mnt = '/mnt/';
  $res = (string) $res;
  if (preg_match('#[^A-Za-z0-9._/-]#', $res)) {
    return FALSE;
  }
  $root = rtrim((string) $aegir_root, '/');
  if ($root === '') {
    return FALSE;
  }
  $acct = '';
  if (strpos($root . '/', $disk) === 0) {
    $acct = substr($root, strlen($disk));
    if ($acct === '' || preg_match('#[^a-z0-9-]#', $acct)) {
      return FALSE;
    }
  }
  $own = $root . '/static/files/';
  $mid = '/files/' . $acct . '/static/files/';
  if (strlen($res) > strlen($own) && strpos($res, $own) === 0) {
    $top = substr($res, strlen($own));
  }
  elseif ($acct !== '' && preg_match('#^' . preg_quote($mnt, '#') . '.+' . preg_quote($mid, '#') . '.#', $res)) {
    $pos = strpos($res, $mid);
    $m = substr($res, 0, $pos);
    if (strpos($m, '/files/') !== FALSE || strpos($m, '/static/') !== FALSE) {
      return FALSE;
    }
    $top = substr($res, $pos + strlen($mid));
  }
  else {
    return FALSE;
  }
  return $top !== '' && $top[0] !== '.';
}

/**
 * Whether a resolved platform root lies where a platform of this account
 * may: inside the account's home, as given or resolved, or in the trees BOA
 * shares between accounts, as BOA's nightly judges a platform before its
 * site steps. A root re-pointed by a link above it, into another account's
 * tree say, does not.
 *
 * @param $root
 *   The platform root, resolved (realpath()).
 * @param $aegir_root
 *   The account's home, /data/disk/<account> or /var/aegir.
 */
function _provision_drupal_platform_root_ok($root, $aegir_root) {
  $all = '/data/all/';
  $disk_all = '/data/disk/all/';
  $anchors = array($all, $disk_all);
  $home = rtrim((string) $aegir_root, '/');
  if ($home !== '') {
    $anchors[] = $home . '/';
    $real = realpath($home);
    if ($real !== FALSE && rtrim($real, '/') !== '') {
      $anchors[] = rtrim($real, '/') . '/';
    }
  }
  $root = rtrim((string) $root, '/') . '/';
  foreach ($anchors as $anchor) {
    if (strpos($root, $anchor) === 0) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * Native files/private symlinking for a single site, delegated to the BOA
 * autosymlink tool running as root via its hardened sudo wrapper.
 *
 * Provision runs unprivileged (the Octopus account user), and the per-account
 * static store (<account>/static/files) is root-managed (the backup subsystem
 * owns it), so the move-and-symlink MUST run privileged -- doing it in
 * unprivileged PHP fails with EACCES creating the store dir. The wrapper
 * validates its arguments and invokes only the narrow single-site autosymlink,
 * which MOVES the site's existing files/private dirs into the store and replaces
 * them with symlinks (it does NOT create empty store dirs). Warn-not-fail: any
 * failure is logged and the site keeps plain dirs. No-op for platforms, the
 * box-wide / per-account kill-switch, or a missing wrapper.
 *
 * @param $url
 *   The site URL.
 * @param $force_unshare
 *   TRUE on clone (break an inherited cross-account share; a fresh clone never
 *   opted into sharing); FALSE on a fresh install.
 * @param $account
 *   Optional Octopus account dir name (e.g. o8). Pass it from the install hook,
 *   which runs BEFORE the site's first verify writes the nginx vhost (autosymlink
 *   then trusts the Drush alias alone). Omit on the clone path (post-verify),
 *   where autosymlink resolves the account from the vhost+alias pair.
 */
function _provision_drupal_native_symlink($url, $force_unshare = FALSE, $account = NULL) {
  if (empty($url) || $url == 'all') {
    return;
  }

  $aegir_root = d('@server_master')->aegir_root;
  // Scope to Octopus-hosted accounts; the master hostmaster account is left as
  // plain dirs.
  if (empty($aegir_root) || strpos($aegir_root, '/data/disk/') !== 0) {
    return;
  }

  // Kill-switch: disable native symlinking without a code change, box-wide
  // (/data/conf) or per-account (static/control).
  if (is_file('/data/conf/disable_native_files_symlink.cnf')
      || is_file($aegir_root . '/static/control/no_native_files_symlink.info')) {
    return;
  }

  // The privileged entry point; absent on non-BOA Aegir or early bootstrap.
  if (!is_file('/usr/local/bin/fix-drupal-site-symlinks.sh')) {
    return;
  }

  // Fail-closed token validation before the values reach a root-level tool.
  if (!preg_match('/^[a-z0-9][a-z0-9._-]*$/i', $url) || strpos($url, '..') !== FALSE) {
    drush_log(dt('[native-symlink] Skipped: unexpected site token @url', array('@url' => $url)), 'warning');
    return;
  }

  // Build the wrapper command. drush_shell_exec sprintf-escapes each %s arg via
  // drush_escapeshellarg, returns a bool, and never throws -- inherently
  // warn-not-fail. The wrapper itself re-validates and runs ONLY the narrow
  // single-site apply (it cannot reach autosymlink's global modes).
  $cmd = 'sudo --non-interactive /usr/local/bin/fix-drupal-site-symlinks.sh --site=%s';
  $args = array($url);
  if (!empty($account)) {
    $cmd .= ' --account=%s';
    $args[] = $account;
  }
  if ($force_unshare) {
    $cmd .= ' --force-unshare';
  }
  array_unshift($args, $cmd);
  $ok = call_user_func_array('drush_shell_exec', $args);

  if ($ok) {
    drush_log(dt('[native-symlink] @url: files/private moved into the per-account store and symlinked', array('@url' => $url)), 'success');
  }
  else {
    // Non-fatal, but operator-actionable: the site keeps plain dirs (or, on a
    // clone, may still share the source store). The install/clone succeeded.
    drush_log(dt('[native-symlink] @url: could not move files into the store (non-fatal); left as plain dirs - manual review if symlinking was expected', array('@url' => $url)), 'warning');
  }
}

/**
 * Clear a site's name of a per-account static store before a fresh install.
 *
 * A new site at a name whose store is still in place (left for a share, or
 * kept by the operator's report-only switch) would otherwise be linked to
 * that store: a fresh install holds only regenerated residue, which the
 * files-storage tool reads as the recovery case a restore needs, and it
 * re-links. The install is the one caller that never owns the store at its
 * name, so the store is set aside first through the same move a Delete
 * makes, and the install is refused while it cannot be: a share names it,
 * a site still reads it, the operator keeps stores in place, or the move
 * failed. Restore keeps the re-link, which exists for it.
 *
 * Returns NONE (no store, or a site outside the store's scope), ARCHIVED,
 * or the reason the store stays: SHARED, KEPT or LEFT.
 *
 * $prefix names the task in the archive's log lines (INSTALL for an
 * install; the copying tasks pass their own, see
 * _provision_drupal_copy_target_store_check()).
 */
function _provision_drupal_install_store_check($url, $prefix = 'INSTALL') {
  if (empty($url) || $url == 'all') {
    return 'NONE';
  }
  $aegir_root = d('@server_master')->aegir_root;
  if (empty($aegir_root) || strpos($aegir_root, '/data/disk/') !== 0) {
    return 'NONE';
  }
  if (!is_file('/usr/local/bin/fix-drupal-site-symlinks.sh')) {
    return 'NONE';
  }
  if (!preg_match('/^[a-z0-9][a-z0-9._-]*$/i', $url) || strpos($url, '..') !== FALSE) {
    return 'NONE';
  }
  $store = $aegir_root . '/static/files/' . $url;
  clearstatcache();
  if (!is_dir($store) && !is_link($store)) {
    return 'NONE';
  }
  // The share file for this exact name, never a pattern: a share declared
  // for a subdomain site does not hold this name.
  if (is_file($aegir_root . '/static/control/share.files.' . $url . '.info')) {
    return 'SHARED';
  }
  if (is_file('/data/conf/disable_orphan_store_archiving.cnf')) {
    return 'KEPT';
  }
  _provision_drupal_archive_static_store($url, $prefix);
  clearstatcache();
  if (!is_dir($store) && !is_link($store)) {
    return 'ARCHIVED';
  }
  return 'LEFT';
}

/**
 * The target name of a clone or a rename, checked for a files store still at
 * that name the way a fresh install checks its own.
 *
 * A clone, and a migrate under a new name, deploy the copy at the target
 * name and then break the copy's inherited link into the source store with
 * the storage tool's unshare, whose collision archive moves a store already
 * at the target name aside with an alert alone (refusing there would leave
 * the deployed copy on another site's store), so a share file naming the
 * store, a registered site still reading it and the operator's switch were
 * all overridden. The check runs in the task's validate hook, before the
 * safety copy: the store is set aside through the same wrapper move
 * (<TASK>/STORE/ARCHIVED), or the task is refused with the install's
 * message while it cannot be (SHARED, KEPT, LEFT). The unshare's own
 * archive then meets only a store made after this check. A migrate that
 * keeps its name has no target to check; Restore's re-link is untouched.
 *
 * @param $task
 *   The log prefix: CLONE or RENAME.
 * @param $new_name
 *   The target's alias (@name) or name; NULL or the site's own name for a
 *   migrate without a rename.
 *
 * @return bool
 *   TRUE when the task may go on; FALSE with the error set.
 */
function _provision_drupal_copy_target_store_check($task, $new_name) {
  $url = ltrim((string) $new_name, '@');
  if ($url === '' || $url == 'all') {
    return TRUE;
  }
  if (d()->type == 'site' && $url == ltrim((string) d()->name, '@')) {
    return TRUE;
  }
  $store_state = _provision_drupal_install_store_check($url, $task);
  if ($store_state == 'SHARED' || $store_state == 'KEPT' || $store_state == 'LEFT') {
    drush_set_error('PROVISION_SITE_STORE_AT_NAME', _provision_drupal_install_store_message($url, $store_state));
    return FALSE;
  }
  return TRUE;
}

/**
 * Whether this site context was never installed: no settings.php at its
 * site path and no database name recorded in it.
 *
 * An install refused in its validate hook (a files store still at the
 * name, a platform without the profile) leaves the panel's site record and
 * its alias and nothing else: the Delete that removes the record has no
 * safety copy to take (the backup would write a settings.php of empty
 * credentials, a warning, and archive nothing), no store of its own (one
 * at its name belongs to another site's history) and no database to drop
 * (the drop warned of an unknown name), and ended in a warning state for
 * nothing. A site whose settings.php alone went missing keeps its database
 * name in the context and is not this case.
 */
function _provision_drupal_site_never_installed() {
  if (d()->type !== 'site') {
    return FALSE;
  }
  if (is_readable(d()->site_path . '/settings.php')) {
    return FALSE;
  }
  return (string) drush_get_option('db_name', '', 'site') === '';
}

/**
 * The oldest release of each Drupal major that works with MySQL 8 or newer.
 *
 * The one place Provision has them. BOA's readiness check has the same ones
 * in classify_codebase() of aegir/tools/bin/codebasecheck: a change here is
 * a change there.
 */
function _provision_drupal_mysql8_floors() {
  return array(
    6 => '6.51',
    7 => '7.76',
    8 => '8.6.0',
  );
}

/**
 * The version of the Drupal core at a platform's root, read from its files,
 * or '' when none of them names one.
 *
 * Never by booting it: an old core ends the process on a newer database. A
 * file that is a link is followed, as a core kept in a shared store needs.
 */
function _provision_drupal_core_version_read($root) {
  $docroot = _provision_platform_real_docroot($root);
  if (!is_string($docroot) || $docroot === '') {
    return '';
  }
  $probes = array(
    '/core/lib/Drupal.php' => '/^\s*const\s+VERSION\s*=\s*[\'"]([^\'"]+)[\'"]/m',
    '/includes/bootstrap.inc' => '/^\s*define\(\s*[\'"]VERSION[\'"]\s*,\s*[\'"]([^\'"]+)[\'"]/m',
    '/modules/system/system.module' => '/^\s*define\(\s*[\'"]VERSION[\'"]\s*,\s*[\'"]([^\'"]+)[\'"]/m',
  );
  foreach ($probes as $file => $pattern) {
    if (!is_file($docroot . $file)) {
      continue;
    }
    $code = @file_get_contents($docroot . $file);
    if (is_string($code) && preg_match($pattern, $code, $match)) {
      return $match[1];
    }
  }
  return '';
}

/**
 * Whether a Drupal core of this version is below its MySQL 8 floor.
 *
 * Only the numbers count, as in the readiness check: 7.76-dev is 7.76. A
 * version that is not numbers and dots up to its suffix is never below.
 */
function _provision_drupal_core_below_mysql8_floor($version) {
  if (!preg_match('/^(([0-9]+)(?:\.[0-9]+)*)(?:[^0-9.].*)?$/D', (string) $version, $match)) {
    return FALSE;
  }
  $floors = _provision_drupal_mysql8_floors();
  $major = (int) $match[2];
  return isset($floors[$major]) && version_compare($match[1], $floors[$major], '<');
}

/**
 * The version of this site's Drupal core when that core does not work with
 * the database server the site is on, or ''.
 *
 * Such a core cannot open a database connection (Drupal 7) or read its list
 * of modules (Drupal 6) on MySQL 8 or newer, so nothing may boot it there.
 * '' as well when the core or the server cannot be read, and on MariaDB,
 * whose version numbers mean something else: the caller then does what it
 * does for any site. PHP 5.6-safe.
 */
function _provision_drupal_core_too_old_for_db() {
  if (d()->type !== 'site' || provision_platform_is_backdrop(d()) || provision_platform_is_foreign_cms(d())) {
    return '';
  }
  $core = _provision_drupal_core_version_read(d()->root);
  if (!_provision_drupal_core_below_mysql8_floor($core)) {
    return '';
  }
  $db = d()->service('db');
  // A session opened for this question alone must not bring a warning into a
  // task that has none.
  if (!is_object($db) || !method_exists($db, 'server_version_quiet')
    || (method_exists($db, 'connect_would_warn') && $db->connect_would_warn())) {
    return '';
  }
  $server = $db->server_version_quiet();
  if (!is_string($server) || stripos($server, 'mariadb') !== FALSE
    || !preg_match('/^([0-9]+)\.[0-9]/', $server, $match) || (int) $match[1] < 8) {
    return '';
  }
  return $core;
}

/**
 * The line a Verify logs right before it starts a core that does not work
 * with this server's database.
 *
 * Everything the Verify does before that start is done by then. A Migrate or
 * a Clone looks for this very line (_provision_drupal_verify_ended_at_old_core()).
 */
function _provision_drupal_old_core_start_line($core) {
  return dt("Drupal @core does not work with this server's database: its start below fails.", array('@core' => $core));
}

/**
 * Whether the Verify of a Migrate's or a Clone's source ended at the start of
 * a core this server's database can never run, and nowhere else.
 *
 * The Verify came as far as that start, and it left one error, whose code and
 * message name the known cause: what MySQL 8 refuses, in an exception (Drupal
 * 7) or a kernel that did not boot (Drupal 8), or a function of a module that
 * was never loaded, in a fatal error (Drupal 6, with the line its caller
 * adds). Any other error, a second one, or a Verify that never came to the
 * start is some other failure. PHP 5.6-safe.
 *
 * @param mixed $result
 *   What the Verify returned to its caller.
 * @param string $core
 *   The core's version, from _provision_drupal_core_too_old_for_db().
 */
function _provision_drupal_verify_ended_at_old_core($result, $core) {
  if ($core === '' || !is_array($result) || empty($result['error_log']) || !is_array($result['error_log'])
    || empty($result['log']) || !is_array($result['log'])) {
    return FALSE;
  }
  $line = _provision_drupal_old_core_start_line($core);
  $started = FALSE;
  foreach ($result['log'] as $entry) {
    if (is_array($entry) && isset($entry['message']) && $entry['message'] === $line) {
      $started = TRUE;
    }
  }
  // A Drupal 7 core before 7.9 asks for no such mode and is refused at its
  // first query on the system table, a word MySQL 8 reserves (error 1064).
  $refused = '/NO_AUTO_CREATE_USER|\b1064\b.*\bsystem\b/s';
  $known = array(
    'DRUSH_EXECUTION_EXCEPTION' => $refused,
    'DRUSH_DRUPAL_KERNEL_BOOT' => $refused,
    'DRUSH_NOT_COMPLETED' => '/Call to undefined function /',
  );
  if ((int) $core === 6) {
    // Pressflow has an exception handler of its own, which under PHP 7 takes
    // the missing function: Drush then names no cause. Running out of memory
    // is still named.
    $known['DRUSH_NOT_COMPLETED'] = '/Call to undefined function |unrecoverable error\.\s*$/D';
  }
  $ended = 0;
  $callers = 0;
  foreach ($result['error_log'] as $code => $messages) {
    foreach ((array) $messages as $message) {
      if ($code === 'DRUSH_APPLICATION_ERROR') {
        $callers++;
      }
      elseif (isset($known[$code]) && preg_match($known[$code], (string) $message)) {
        $ended++;
      }
      else {
        return FALSE;
      }
    }
  }
  return $started && $ended === 1 && $callers <= (isset($result['error_log']['DRUSH_NOT_COMPLETED']) ? 1 : 0);
}

/**
 * The version of the source's core when a Migrate or Clone may go on past a
 * Verify that fails at starting it, or ''.
 *
 * Only towards a platform whose own core works here: towards another one, or
 * on the site's own platform, the copy could not be built either, and the
 * task had better end at the Verify.
 *
 * @param string $platform
 *   The target platform's context name; NULL for the site's own.
 */
function _provision_drupal_old_core_to_leave($platform = NULL) {
  $core = _provision_drupal_core_too_old_for_db();
  if ($core === '') {
    return '';
  }
  $target = is_null($platform) ? d()->platform : d($platform);
  if (!is_object($target) || empty($target->root)
    || _provision_drupal_core_below_mysql8_floor(_provision_drupal_core_version_read($target->root))) {
    return '';
  }
  return $core;
}

/**
 * Verify a Migrate's or a Clone's source site through the panel.
 *
 * It saves the site's settings from the panel's record, its aliases among
 * them, and it ends the task early when the site cannot verify: keep it.
 *
 * With $old_core, a core this server's database can never run, the Verify is
 * the same and only its end is read here: its failure at starting that core
 * does not end the task, every other failure does. Its errors would otherwise
 * be this task's own, and the panel would show a finished move as failed.
 *
 * @param string $site
 *   The site's context name.
 * @param string $old_core
 *   What _provision_drupal_old_core_to_leave() returned.
 * @param string $task
 *   The task's name for the log line; '' to say nothing.
 */
function _provision_drupal_verify_source($site, $old_core = '', $task = '') {
  if ($old_core === '') {
    provision_backend_invoke('@hostmaster', 'hosting-task', array($site, 'verify'), array('force' => TRUE));
    return;
  }
  $result = drush_invoke_process('@hostmaster', 'hosting-task', array($site, 'verify'), array('force' => TRUE), array(
    'method' => 'GET',
    'integrate' => FALSE,
    'dispatch-using-alias' => TRUE,
    'drush-script' => DRUSH_COMMAND,
  ));
  if (_provision_drupal_verify_ended_at_old_core($result, $old_core)) {
    if ($task !== '') {
      drush_log(dt("This site could not be checked on its old platform: Drupal @core does not work with this server's database. The @task goes on; the copy is built and updated on the new platform.", array('@core' => $old_core, '@task' => $task)), 'notice');
    }
    return;
  }
  if (is_array($result) && !empty($result['error_log']) && is_array($result['error_log'])) {
    foreach ($result['error_log'] as $code => $messages) {
      foreach ((array) $messages as $message) {
        drush_set_error($code, $message);
      }
    }
  }
  // Its errors were held back: a Verify that died before it could report them
  // must not pass for one that had none.
  if ((!is_array($result) || !empty($result['error_status'])) && !drush_get_error()) {
    drush_set_error('PROVISION_SOURCE_VERIFY_NO_RESULT', dt('The check of this site on its old platform failed and did not say why.'));
  }
}

/**
 * The install refusal for a store still at the new site's name.
 *
 * Built from what the account can see (the share file, the host's switch);
 * a store the wrapper left says only that a site still reads it or the
 * move failed, never what the wrapper printed.
 */
function _provision_drupal_install_store_message($url, $state) {
  $args = array('@url' => $url, '@store' => '~/static/files/' . $url);
  if ($state == 'SHARED') {
    return dt('A files store is still at @store and a share file names it (static/control/share.files.@url.info), so another site reads it and this new site cannot take the name. Remove the share file if no site uses the store any more, or ask your host to archive or move it, then run the task again.', $args);
  }
  if ($state == 'KEPT') {
    return dt('A files store is still at @store and your host keeps stores in place, so this new site cannot take the name until the store is moved. Ask your host to archive or move it, then run the task again.', $args);
  }
  return dt('A files store is still at @store and could not be set aside: a site still reads it, or the move failed, and your host can see why. Ask your host to archive or move it, then run the task again.', $args);
}

/**
 * Set a site's per-account static store aside at delete time.
 *
 * The Delete task removes the site directory and its two links, never the
 * store (<account>/static/files/<uri>), which is root-managed; until now the
 * leftover waited for the nightly autosymlink sweep (an opt-in on self-hosted
 * boxes), and a site recreated under the same name found it archived aside
 * only then. This asks the same privileged wrapper for the same move now:
 * static/files/.archived/<stamp>/<uri>/, never a deletion. Warn-not-fail;
 * runs BEFORE the alias is removed because the wrapper proves ownership
 * through it. No-op without a store, outside Octopus accounts, or without
 * the wrapper.
 * $prefix names the task in the log lines: DELETE for the site delete,
 * RENAME for a migrate under a new name, whose old-name store is left
 * behind the same way once the target has its own copy.
 */
function _provision_drupal_archive_static_store($url, $prefix = 'DELETE') {
  if (empty($url) || $url == 'all') {
    return;
  }
  $prefix = preg_replace('/[^A-Z]/', '', strtoupper((string) $prefix));
  if ($prefix === '') {
    $prefix = 'DELETE';
  }
  $aegir_root = d('@server_master')->aegir_root;
  if (empty($aegir_root) || strpos($aegir_root, '/data/disk/') !== 0) {
    return;
  }
  if (!is_file('/usr/local/bin/fix-drupal-site-symlinks.sh')) {
    return;
  }
  if (!preg_match('/^[a-z0-9][a-z0-9._-]*$/i', $url) || strpos($url, '..') !== FALSE) {
    drush_log(dt($prefix . '/STORE/SKIP unexpected site token @url', array('@url' => $url)), 'warning');
    return;
  }
  $store = $aegir_root . '/static/files/' . $url;
  if (!is_dir($store) && !is_link($store)) {
    drush_log(dt($prefix . '/STORE/NONE no per-account static store at @store', array('@store' => $store)), 'info');
    return;
  }
  // The operator's switch for report-only orphan handling holds this hand
  // too: the store stays at its live name, and the task says so.
  if (is_file('/data/conf/disable_orphan_store_archiving.cnf')) {
    drush_log(dt($prefix . '/STORE/KEPT @url: store left at @store (operator switch /data/conf/disable_orphan_store_archiving.cnf)', array('@url' => $url, '@store' => $store)), 'info');
    return;
  }
  $account = basename($aegir_root);
  drush_log(dt($prefix . '/STORE/ARCHIVE setting @store aside under static/files/.archived (the wrapper, as root)', array('@store' => $store)), 'info');
  $ok = drush_shell_exec('sudo --non-interactive /usr/local/bin/fix-drupal-site-symlinks.sh --site=%s --account=%s --archive-store', $url, $account);
  clearstatcache();
  if ($ok && !is_dir($store) && !is_link($store)) {
    drush_log(dt($prefix . '/STORE/ARCHIVED @url: store set aside under @arch, nothing deleted', array('@url' => $url, '@arch' => $aegir_root . '/static/files/.archived/')), 'success');
  }
  else {
    drush_log(dt($prefix . '/STORE/LEFT @url: store still at @store (the wrapper declined or failed; see /var/log/boa/autosymlink.log): a share names it, a registered site still reads it through its link, or the move failed; review by hand, the nightly sweep takes it only once no share names it and nothing reads it', array('@url' => $url, '@store' => $store)), 'warning');
  }
}

/**
 * Make a directory tree owner-writable so a recursive delete can proceed.
 *
 * Drupal's installer leaves a fresh site directory without write bits
 * (measured 0555 on a site deleted before its first Verify; a Verify sets
 * 0755); unlink() of anything inside then fails and the directory survives
 * the Delete task with its settings.php. Directories only, symlinks never
 * followed, best effort (chmod needs ownership, not write permission). The
 * walk works from inside each directory, as _provision_recursive_delete()
 * does, so a link swapped in for a directory while it runs is never followed.
 */
function _provision_drupal_make_tree_writable($path) {
  clearstatcache();
  if (!is_dir($path) || is_link($path)) {
    return;
  }
  $home = getcwd();
  $here = _provision_drupal_make_tree_writable_enter($path);
  if ($here !== FALSE) {
    _provision_drupal_make_tree_writable_walk($here);
  }
  if ($home === FALSE || !@chdir($home)) {
    @chdir(dirname($path));
  }
}

/**
 * Enter $target as _provision_recursive_delete_enter() does, then give the
 * working directory its owner's bits.
 *
 * A directory its owner cannot enter gets the bits by its name first, before
 * any change of directory: the one step taken by name, and only where lstat()
 * reads a directory its owner may not enter.
 */
function _provision_drupal_make_tree_writable_enter($target) {
  clearstatcache();
  $l = @lstat($target);
  if ($l === FALSE || ($l['mode'] & 0170000) != 0040000) {
    return FALSE;
  }
  if (!($l['mode'] & 0100)) {
    @chmod($target, ($l['mode'] & 0777) | 0700);
  }
  $here = _provision_recursive_delete_enter($target);
  if ($here === FALSE) {
    return FALSE;
  }
  if (($here['mode'] & 0700) != 0700) {
    @chmod('.', ($here['mode'] & 0777) | 0700);
  }
  return $here;
}

/**
 * Walk the working directory's subdirectories; FALSE once the walk can no
 * longer tell where it is, and nothing more is changed.
 */
function _provision_drupal_make_tree_writable_walk($here) {
  $entries = @scandir('.');
  if ($entries === FALSE) {
    return TRUE;
  }
  foreach ($entries as $entry) {
    if ($entry == '.' || $entry == '..') {
      continue;
    }
    clearstatcache();
    $l = @lstat($entry);
    if ($l === FALSE || ($l['mode'] & 0170000) != 0040000) {
      continue;
    }
    $in = _provision_drupal_make_tree_writable_enter($entry);
    if ($in !== FALSE) {
      if (!_provision_drupal_make_tree_writable_walk($in)) {
        return FALSE;
      }
      @chdir('..');
    }
    if (!_provision_recursive_delete_is_here($here)) {
      return FALSE;
    }
  }
  return TRUE;
}

/**
 * Re-establish native files symlinking after a restore.
 *
 * A files-carrying archive extracts files/private as populated real dirs, so
 * the deploy swap leaves the site with plain dirs on the platform partition
 * and its per-account store orphaned: run the narrow conversion (as clone and
 * migrate do), WITHOUT force-unshare - restore re-deploys the same site, and
 * a deliberately shared store must stay shared (sharing is honoured
 * everywhere except cloning).
 *
 * A files-LESS archive (the DB-only backup mode) extracts files/private as
 * near-empty real dirs holding only tar exclusion residue. Converting those
 * into the store would archive the live store content aside and serve empty
 * dirs - and merely skipping would defer the same damage to the nightly
 * sweep. Re-point such dirs at the existing store instead: the DB comes from
 * the archive, the files keep their pre-restore state.
 */
function _provision_drupal_native_symlink_after_restore($url) {
  $aegir_root = d('@server_master')->aegir_root;
  // Scope to Octopus-hosted accounts, like _provision_drupal_native_symlink.
  if (empty($aegir_root) || strpos($aegir_root, '/data/disk/') !== 0) {
    return;
  }
  $symlink_disabled = is_file('/data/conf/disable_native_files_symlink.cnf')
    || is_file($aegir_root . '/static/control/no_native_files_symlink.info');
  $site_path = d()->site_path;
  $store_base = $aegir_root . '/static/files/' . $url;
  $convert = FALSE;
  foreach (array('files', 'private') as $type) {
    $path = $site_path . '/' . $type;
    if (is_link($path) || !is_dir($path)) {
      // Symlink-preserving archive member (or absent): nothing was
      // materialised for this type; the link still points where it pointed
      // when the archive was taken.
      continue;
    }
    if (_provision_drupal_extracted_dir_has_content($path, $type)) {
      $convert = TRUE;
      continue;
    }
    $store = $store_base . '/' . $type;
    if (!is_dir($store)) {
      // Nothing to preserve; leave the empty dir to normal conversion.
      $convert = TRUE;
      continue;
    }
    if ($symlink_disabled) {
      drush_log(dt('[native-symlink] @url: restored archive carried no @type content; native symlinking is disabled, so the pre-restore content stays unlinked in the store at @store', array('@url' => $url, '@type' => $type, '@store' => $store)), 'warning');
      continue;
    }
    // The residue-only verdict above makes a recursive delete safe: the tree
    // holds only regenerated skeleton dirs and administrative stamp files
    // (deploy re-creates the standard subdir skeleton before this hook runs,
    // so a bare rmdir would fail).
    _provision_recursive_delete($path);
    if (!@file_exists($path) && @symlink($store, $path)) {
      // This is the preservation design working as intended (DB from the
      // archive, files keep their pre-restore state) - inform, don't alarm.
      drush_log(dt('[native-symlink] @url: restored archive carried no @type content; kept the existing store content and re-linked it', array('@url' => $url, '@type' => $type)), 'notice');
    }
    else {
      drush_log(dt('[native-symlink] @url: restored archive carried no @type content and the extracted dir could not be re-linked to the store - manual review required', array('@url' => $url, '@type' => $type)), 'warning');
    }
  }
  if ($convert) {
    _provision_drupal_native_symlink($url, FALSE);
  }
}

/**
 * TRUE when an extracted dir holds anything beyond regenerated residue.
 *
 * Deploy re-creates the standard skeleton (empty subdirs, core .htaccess,
 * the BOA ownership/permissions stamp files, tar exclusion tags) inside a
 * freshly extracted files/private dir before the restore hook runs, so only
 * a real file, a symlink, or an unexpectedly deep tree counts as content.
 * The backup-excluded cache subtrees (css/js/php aggregates, compiled
 * containers on Valkey-less D8+ sites, CiviCRM template caches) are never
 * carried by any archive, so anything inside them was regenerated by the
 * deploy/verify bootstraps after extraction - skip them wholesale.
 */
function _provision_drupal_extracted_dir_has_content($path, $type, $rel = '', $depth = 0) {
  if ($depth > 6) {
    return TRUE;
  }
  $skips = array();
  if (defined('PROVISION_BACKUP_EXCLUDED_DIRECTORIES')) {
    $prefix = './' . $type . '/';
    foreach (PROVISION_BACKUP_EXCLUDED_DIRECTORIES as $excluded) {
      if (strpos($excluded, $prefix) === 0) {
        $skips[] = substr($excluded, strlen($prefix));
      }
    }
  }
  elseif ($type === 'files') {
    $skips = array('advagg_css', 'advagg_js', 'civicrm/templates_c', 'css', 'js', 'php', 'tmp');
  }
  else {
    $skips = array('temp');
  }
  $entries = @scandir($path);
  if (!is_array($entries)) {
    return TRUE;
  }
  foreach ($entries as $entry) {
    if ($entry === '.' || $entry === '..') {
      continue;
    }
    if ($entry === 'exclude.tag' || $entry === '.htaccess'
      || preg_match('/^(ownership|permissions)-fixed-[0-9]+\.pid$/', $entry)) {
      continue;
    }
    $entry_rel = ($rel === '') ? $entry : $rel . '/' . $entry;
    $full = $path . '/' . $entry;
    if (is_link($full)) {
      return TRUE;
    }
    if (is_dir($full)) {
      if (in_array($entry_rel, $skips, TRUE)) {
        continue;
      }
      if (_provision_drupal_extracted_dir_has_content($full, $type, $entry_rel, $depth + 1)) {
        return TRUE;
      }
      continue;
    }
    return TRUE;
  }
  return FALSE;
}

/**
 * Call the core file_create_htaccess() functions.
 *
 * Unlink the files first to avoid permission issues.
 * If drupal already created the file then it's owned by e.g. www-data and aegir can not chmod those.
 *
 * @see https://drupal.org/SA-CORE-2013-003
 */
function _provision_drupal_ensure_htaccess_update() {

  // Add platform root auto-discovery to avoid confusing
  // Composer based D8+ codebase root with Drupal real root.
  d()->root = provision_auto_fix_platform_root(d()->root);

  if (drush_drupal_major_version() == 7) {

    // Copied from modules/system/system.install system_requirements()
    $htaccess_files['public://.htaccess'] = array(
      'directory' => variable_get('file_public_path', conf_path() . '/files'),
    );
    if ($private_files_directory = variable_get('file_private_path')) {
      $htaccess_files['private://.htaccess'] = array(
        'directory' => $private_files_directory,
      );
    }
    $htaccess_files['temporary://.htaccess'] = array(
      'directory' => variable_get('file_temporary_path', file_directory_temp()),
    );
    foreach ($htaccess_files as $htaccess_file => $info) {
      $at = _provision_drupal_htaccess_dir($info['directory']);
      if ($at === FALSE) {
        continue;
      }
      if (_provision_drupal_htaccess_here($at, 7)) {
        drush_log(dt('Updated @file to match http://drupal.org/SA-CORE-2013-003', array('@file' => $info['directory'] . '/.htaccess')), 'notice');
        $path = file_stream_wrapper_get_instance_by_uri($htaccess_file)->getDirectoryPath();
        d()->service('http')->sync(d()->root . '/' . $info['directory'] . '/.htaccess');
      }
    }
  }
  elseif (drush_drupal_major_version() == 6 && function_exists('file_create_htaccess')) {

    // Copied from modules/system/system.install system_requirements()
    $htaccess_files['files_htaccess'] = array(
      'directory' => file_directory_path(),
    );
    $htaccess_files['temporary_files_htaccess'] = array(
      'directory' => file_directory_temp(),
    );
    foreach ($htaccess_files as $key => $info) {
      $at = _provision_drupal_htaccess_dir($info['directory']);
      if ($at === FALSE) {
        continue;
      }
      if (_provision_drupal_htaccess_here($at, 6)) {
        drush_log(dt('Updated @file to match http://drupal.org/SA-CORE-2013-003', array('@file' => $info['directory'] . '/.htaccess')), 'notice');
        d()->service('http')->sync(d()->root . '/' . $info['directory'] . '/.htaccess');
      }
    }
  }
}

/**
 * Where the .htaccess update acts for one of a site's files directories: its
 * physical path, or FALSE to leave it alone.
 *
 * The directory comes from the site's own settings, so it is judged by the
 * store rule of the site dir (_provision_drupal_store_place()), in the form
 * relative to the platform root. Both are tidied first: a
 * "<root>//sites/<uri>/..." spelling must not lose its platform root and be
 * read as "/sites/<uri>/...", which exists nowhere. A directory that does not
 * exist gets nothing.
 */
function _provision_drupal_htaccess_dir($dir) {
  $dir = _provision_drupal_path_tidy($dir);
  $root = _provision_drupal_path_tidy(d()->root) . '/';
  if (strpos($dir, $root) === 0) {
    $dir = substr($dir, strlen($root));
  }
  $place = _provision_drupal_store_place($dir, 'sites/' . d()->uri);
  if ($place === FALSE || $place['dir'] === NULL || $place['rest']) {
    return FALSE;
  }
  return $place['dir'];
}

/**
 * The .htaccess update of one directory, made inside it.
 *
 * The physical directory $at is entered for real (chdir(), then getcwd()
 * must name it) and the file is read, removed and written there by name, so
 * a link put on the way since $at was judged is never followed. A .htaccess
 * that is itself a link is left as it is. The core's file_create_htaccess()
 * makes the file in a directory of the backend's own
 * (_provision_drupal_htaccess_made()) before the old one is removed; it is
 * then created here with what the core wrote and its mode
 * (Provision_FileSystem::_create_here()), which fails on any name there, a
 * link planted since the removal included. Without such a directory the old
 * file stays, with a warning.
 *
 * @param $at
 *   The physical path of the directory (_provision_drupal_htaccess_dir()).
 * @param $major
 *   The Drupal major version, 6 or 7.
 *
 * @return
 *   TRUE when the file was missing or stale and written anew.
 */
function _provision_drupal_htaccess_here($at, $major) {
  $cwd = getcwd();
  $done = FALSE;
  if (@chdir($at) && getcwd() === $at && !is_link('.htaccess')) {
    // Check for the string which was added to the recommended .htaccess file
    // in the latest security update.
    if (!file_exists('.htaccess') || !($contents = @file_get_contents('.htaccess')) || strpos($contents, 'Drupal_Security_Do_Not_Remove_See_SA_2013_003') === FALSE) {
      // What the core writes is made first: the old file stays until the new
      // one can take its place.
      $made = _provision_drupal_htaccess_made($major);
      if ($made === FALSE) {
        drush_log(dt('Could not update @path: no usable temporary directory', array('@path' => $at . '/.htaccess')), 'warning');
      }
      elseif (@chdir($at) && getcwd() === $at && !is_link('.htaccess')) {
        // Aegir specific
        @unlink('.htaccess');
        // A name still there (not removable) is left, as the core leaves a
        // file it finds.
        if ($made !== NULL && !file_exists('.htaccess') && !is_link('.htaccess') && !provision_file()->_create_here('.htaccess', $made['lines'], $made['mode'])) {
          drush_log(dt('Could not write @path', array('@path' => $at . '/.htaccess')), 'warning');
        }
        $done = TRUE;
      }
    }
  }
  if ($cwd !== FALSE) {
    chdir($cwd);
  }
  return $done;
}

/**
 * What the core's file_create_htaccess() writes for a directory with no
 * .htaccess, made in a new 0700 directory of the backend's own: an array of
 * 'lines' and 'mode', NULL when the core writes nothing (BOA's own cores
 * under Drush), or FALSE when that directory cannot be made, entered and
 * judged the backend's alone.
 *
 * The core writes and changes the mode by path, so in a site's directory a
 * link planted at the name after the update removed the old file is
 * followed. The new directory is entered for real and checked (this user's,
 * nothing for group or other) before the core runs there on '.'; it is left
 * by path and removed.
 *
 * @param $major
 *   The Drupal major version, 6 or 7.
 */
function _provision_drupal_htaccess_made($major) {
  $base = realpath(sys_get_temp_dir());
  if ($base === FALSE) {
    return FALSE;
  }
  $tmp = rtrim($base, '/') . '/provision-htaccess-' . getmypid() . '-' . mt_rand();
  if (!@mkdir($tmp, 0700)) {
    return FALSE;
  }
  $made = FALSE;
  clearstatcache();
  if (@chdir($tmp) && getcwd() === $tmp && fileowner('.') === posix_geteuid() && !(fileperms('.') & 0077)) {
    $made = NULL;
    file_create_htaccess('.', ($major == 7) ? FALSE : NULL);
    clearstatcache();
    if (is_file('.htaccess') && !is_link('.htaccess') && ($lines = @file_get_contents('.htaccess')) !== FALSE) {
      $made = array('lines' => $lines, 'mode' => fileperms('.htaccess') & 0666);
    }
    @unlink('.htaccess');
  }
  @chdir($base);
  @rmdir($tmp);
  return $made;
}

/**
 * Runs an external script to reload all the various drupal caches
 */
function _provision_drupal_rebuild_caches() {
  if (d()->type === 'site') {
    if (drush_drupal_major_version() < 13) {
      drush_include_engine('drupal', 'clear');
    }
  }
}

/**
 * The shell line for one site-local Drush call, run by the backend's own PHP.
 *
 *   exec '<php>' 'vendor/drush/drush/drush.php' '<arg>' ...
 *
 * from the app root. Two shells run this line the same way: websh, BOA's
 * /bin/sh, execs a quoted absolute argv[0] verbatim (its fast lane for a
 * caller that already resolved the binary), and plain dash, which BOA leaves
 * as /bin/sh for the length of a Barracuda pass, runs the exec as written.
 * The bare launcher form ('vendor/drush/drush/drush.php ...') depends on
 * websh rewriting it with the account's PHP: under dash it is executed as a
 * file, and Drush 11's drush.php carries no shebang, so the line died as a
 * shell script ("cannot open ?php") whenever a task ran during a pass.
 * Measured on a BOA box, 2026-09-08.
 *
 * The interpreter is the one this backend runs under: the account's pinned
 * CLI PHP, chosen by websh when it launched Aegir's Drush 8, the same one it
 * would choose for the site-local Drush (_provision_site_local_php()), and
 * it runs on that interpreter's own php.ini (-c, _provision_site_local_php_ini()):
 * a modern Drush refuses to start under any non-empty open_basedir, so the
 * ini is never left to the environment (PHPRC) of whatever shell or
 * launcher stands between this backend and the child. Every
 * argument is escaped here; the caller passes the string to
 * drush_shell_cd_and_exec() as ONE argument (no sprintf, so a '%' in an
 * argument is safe), or prefixes it with its own 'cd <dir> && ' when it
 * needs the exit status from exec().
 *
 * @param array $args      Drush arguments and options, unescaped.
 * @param array $php_opts  Interpreter options placed before the launcher
 *                         (the D11+ site-install's -d ini settings), unescaped.
 * @return string
 */
function _provision_site_local_drush_cmd($args, $php_opts = array()) {
  return _provision_php_script_cmd('vendor/drush/drush/drush.php', $args, $php_opts);
}

/**
 * The shell line for one call of core's dr, for a Drush 15 codebase.
 *
 *   exec '<php>' -c '<ini>' '<app root>/vendor/bin/dr' ['--url=https://<uri>'] '<arg>' ...
 *
 * run from the docroot, on the backend's own interpreter and ini as every
 * site-local run here. Composer's vendor/bin/dr, never core/scripts/dr: run
 * directly that file looks for vendor/ beside the docroot and dies where the
 * build keeps vendor/ above it. --url names the host for links; the site
 * itself is chosen by DRUPAL_DEV_SITE_PATH, which the caller sets
 * (_provision_site_local_dr_run()): with --url alone dr reads sites/default,
 * finds no site there and answers 'Command ... is not defined' (measured on a
 * BOA box, Drupal 12.0.0-beta2 with Drush 15.x-dev).
 *
 * @param string $dr   vendor/bin/dr, as _provision_codebase_cli() found it.
 * @param string $uri  The site's uri, or '' for a call that needs no site.
 * @param array $args  dr arguments and options, unescaped.
 * @return string
 */
function _provision_site_local_dr_cmd($dr, $uri, $args) {
  $all = array();
  if ((string) $uri !== '') {
    $all[] = '--url=https://' . $uri;
  }
  foreach ((array) $args as $arg) {
    $all[] = $arg;
  }
  return _provision_php_script_cmd((string) $dr, $all);
}

/**
 * Run core's dr once for the current site, from its docroot.
 *
 * DRUPAL_DEV_SITE_PATH (sites/<uri>) and the cloaked credentials reach the
 * child only through the real environment, set right before the run and
 * cleared right after it, so no later run inherits them. Every dr call needs
 * an unlocked codebase: at rest dr exits 255 and prints nothing.
 *
 * @param string $dr    vendor/bin/dr.
 * @param array $args   dr arguments and options, unescaped.
 * @return array
 *   'ok' (exit 0) and 'output' (the lines it printed, stderr included).
 */
function _provision_site_local_dr_run($dr, $args) {
  $uri = (string) d()->uri;
  putenv('DRUPAL_DEV_SITE_PATH=sites/' . $uri);
  provision_prepare_environment_subprocess();
  $ok = (bool) drush_shell_cd_and_exec((string) d()->root, _provision_site_local_dr_cmd($dr, $uri, $args));
  provision_clear_environment_subprocess();
  putenv('DRUPAL_DEV_SITE_PATH');
  return array('ok' => $ok, 'output' => drush_shell_exec_output());
}

/**
 * Command line running any PHP script on the backend's own interpreter and
 * that interpreter's own php.ini: exec '<php>' -c '<ini>' [opts] '<script>' args.
 *
 * The shell's own ini policy never reaches the child: whatever PHPRC a shell
 * or launcher in between exports, this form runs the script on its
 * interpreter's stock ini (-c beats PHPRC), so an ini carrying an
 * open_basedir, which every modern Drush refuses at preflight, cannot stop
 * it before it does anything.
 *
 * $php names another interpreter for a script whose own floor the backend's
 * does not clear; it runs on that interpreter's own php.ini the same way.
 */
function _provision_php_script_cmd($script, $args, $php_opts = array(), $php = NULL) {
  if ($php === NULL || $php === '') {
    $php = _provision_site_local_php();
  }
  $cmd = 'exec ' . escapeshellarg($php);
  $ini = _provision_site_local_php_ini($php);
  if ($ini !== '') {
    $cmd .= ' -c ' . escapeshellarg($ini);
  }
  foreach ((array) $php_opts as $opt) {
    $cmd .= ' ' . escapeshellarg((string) $opt);
  }
  $cmd .= ' ' . escapeshellarg((string) $script);
  foreach ((array) $args as $arg) {
    $cmd .= ' ' . escapeshellarg((string) $arg);
  }
  return $cmd;
}

/**
 * The account's Drush 10 launcher as a script path for _provision_php_script_cmd():
 * /usr/bin/drush10 resolves to a PHP script (vendor/bin/drush) on a BOA box;
 * empty when no such launcher exists.
 */
function _provision_drush10_script() {
  $launcher = '/usr/bin/drush10';
  if (is_link($launcher)) {
    $target = realpath($launcher);
    if ($target !== FALSE && is_file($target)) {
      return $target;
    }
  }
  elseif (is_file($launcher)) {
    return $launcher;
  }
  return '';
}

/**
 * The interpreter BOA's Drush 10 tree runs on from this backend.
 *
 * The tree carries the Composer platform check of its own build (PHP 8.1 on
 * the trees BOA ships), which stops it at autoload below that version, while
 * a backend may run on less: a Drupal 8 site cannot run on PHP 8, and the
 * rollback of its failed Migrate converts the aliases on the source's PHP.
 * The backend's own interpreter when it clears the tree's floor, else the
 * newest installed /opt/phpNN that does, the choice websh makes for a drush10
 * line below the floor; '' when none does. The converter loads no codebase,
 * so the PHP it runs on changes nothing in what it writes.
 *
 * @param string $script
 *   The tree's launcher script (_provision_drush10_script()).
 *
 * @return array
 *   array($php, $floor): the interpreter, '' when none clears the floor, and
 *   the floor as a PHP_VERSION_ID.
 */
function _provision_drush10_php($script) {
  // The file and the 8.1 fallback websh reads for the same tree.
  $floor = 80100;
  foreach (array('/../composer/platform_check.php', '/../../composer/platform_check.php') as $rel) {
    $file = dirname($script) . $rel;
    if (is_file($file)) {
      $code = @file_get_contents($file);
      if (is_string($code) && preg_match('/PHP_VERSION_ID\s*>=\s*([0-9]{5,6})/', $code, $m)) {
        $floor = (int) $m[1];
      }
      break;
    }
  }
  $own = _provision_site_local_php();
  if ($own === PHP_BINARY && PHP_VERSION_ID >= $floor) {
    return array($own, $floor);
  }
  // Compared by major and minor, as websh does: 80100 is 81.
  $floor_mm = (int) ($floor / 10000) * 10 + (int) (($floor % 10000) / 100);
  foreach (array('86', '85', '84', '83', '82', '81', '80', '74') as $v) {
    $php = '/opt/php' . $v . '/bin/php';
    if ((int) $v >= $floor_mm && is_executable($php)) {
      return array($php, $floor);
    }
  }
  return array('', $floor);
}

/**
 * Convert the account's Drush 8 aliases into the Drush 10+ yml aliases.
 *
 * Runs the tree's script on an interpreter chosen here and on that
 * interpreter's own ini (see _provision_php_script_cmd()), not on whatever
 * /bin/sh picks for the bare `drush10` launcher (kept only as the fallback
 * when /usr/bin/drush10 resolves to no file): websh's choice between passes,
 * the launcher's own `env php` shebang while a pass has /bin/sh on dash. The
 * interpreter is the backend's own unless it is below the Drush 10 tree's
 * floor (_provision_drush10_php()). Given a destination, Drush 10.6.2's
 * converter looks for each yml by its bare name in its working directory
 * (the account home here), finds none and so re-converts every alias on
 * every run: a rewritten drushrc alias is carried over by the next run
 * whatever the mtimes, except into a yml edited by hand or left without its
 * checksum file, which the converter keeps. Never silent: a failed
 * conversion is a warning, one no installed PHP can run an advisory naming
 * the tree.
 *
 * @param string $aegir_root
 *   The account home holding .drush.
 *
 * @return bool|null
 *   TRUE when converted, FALSE when the converter failed, NULL when no
 *   installed PHP clears the tree's floor.
 */
function _provision_drush10_alias_convert($aegir_root) {
  $drush10 = _provision_drush10_script();
  if ($drush10 !== '') {
    list($php, $floor) = _provision_drush10_php($drush10);
    $floor_txt = (int) ($floor / 10000) . '.' . (int) (($floor % 10000) / 100);
    if ($php === '') {
      drush_log(dt("DRUSH/TEN/ALIASES/SKIP Drush 9+ aliases not converted: BOA's Drush 10 tree needs PHP @floor or newer and none is installed (a server tool, not the site's codebase)", array('@floor' => $floor_txt)), 'advisory');
      return NULL;
    }
    if ($php !== _provision_site_local_php()) {
      drush_log(dt("DRUSH/TEN/ALIASES/PHP @php for BOA's Drush 10 tree, which needs PHP @floor or newer; this task runs on @own", array('@php' => $php, '@floor' => $floor_txt, '@own' => _provision_site_local_php())), 'info');
    }
    $alias_cmd = _provision_php_script_cmd($drush10, array('site:alias-convert', $aegir_root . '/.drush/sites', '--yes'), array(), $php);
  }
  else {
    $alias_cmd = 'drush10 site:alias-convert ~/.drush/sites --yes';
  }
  drush_log(dt('DRUSH/TEN/ALIASES/UPDATE site:alias-convert ~/.drush/sites --yes in @aegir_root', array('@aegir_root' => $aegir_root)), 'info');
  // A server alias's yml twin carries its database DSN, which the drushrc
  // alias keeps from the account's group at 0400; the converter writes new
  // twins at the umask, so this run's is the owner's alone.
  $umask = umask(077);
  $result = drush_shell_cd_and_exec($aegir_root, $alias_cmd);
  umask($umask);
  $lines = drush_shell_exec_output();
  $output = implode('', $lines);
  $shown = _provision_drush10_alias_convert_output($lines);
  if (!$result || preg_match('/\[(preflight|error)\]/i', $output)) {
    // Named as the server's tool: its output (a Composer platform error above
    // all) otherwise reads as a fault in the site's own codebase.
    drush_log("DRUSH/TEN/ALIASES/FAIL BOA's Drush 10 (" . (($drush10 !== '') ? $drush10 : 'drush10') . ") did not convert the Drush 9+ aliases: " . (($shown !== '') ? $shown : 'no error text'), 'warning');
    return FALSE;
  }
  drush_log("DRUSH/TEN/ALIASES/LOG " . (($shown !== '') ? $shown : 'no alias file written'));
  return TRUE;
}

/**
 * The alias converter's output as a task log may show it.
 *
 * site:alias-convert ends by printing every alias it found and wrote as yml:
 * the database admin DSN of each server alias, each site's HTTP basic auth
 * password, the account's whole site list. The panel shows a task's log to
 * the site owner, so that listing (legacy_files: onward) is dropped. What
 * comes before it is the converter's own log lines, or the error that
 * stopped it; a DSN password or a password value left there is masked.
 *
 * PHP 5.6-safe.
 *
 * @param array $lines
 *   The converter's output, drush_shell_exec_output().
 *
 * @return string
 *   The kept lines, trimmed and joined by a space; '' when none.
 */
function _provision_drush10_alias_convert_output($lines) {
  $kept = array();
  foreach ((array) $lines as $line) {
    if (preg_match('/^(legacy_files|converted_files):/', $line)) {
      break;
    }
    $line = trim($line);
    if ($line !== '') {
      $kept[] = $line;
    }
  }
  $text = implode(' ', $kept);
  $text = preg_replace('#(\w+://[^:@/\s\'"]*:)[^\s\'"]*@#', '$1***@', $text);
  return preg_replace('/(\w*pass(?:wd|word)?[\'"]?\s*(?:=>|:|=)\s*)(?:\'[^\']*\'|"[^"]*"|[^\s,;]+)/i', '$1***', $text);
}

/**
 * The PHP interpreter every site-local subprocess of this backend runs under.
 *
 * PHP_BINARY is the interpreter of this very process: the account's pinned
 * CLI PHP, which websh selected when it launched Aegir's Drush 8. 'php' only
 * when the constant is unusable (never on a real box).
 *
 * @return string
 */
function _provision_site_local_php() {
  return (defined('PHP_BINARY') && PHP_BINARY !== '' && is_executable(PHP_BINARY)) ? PHP_BINARY : 'php';
}

/**
 * The php.ini a site-local subprocess runs on: the interpreter's own.
 *
 * BOA installs each PHP under /opt/phpNN with its php.ini at
 * /opt/phpNN/lib/php.ini; that file is what the web and the box's CLI run on,
 * and it carries no open_basedir. Empty when the interpreter is not laid out
 * that way (the caller then adds no -c and the child inherits the environment).
 *
 * @param string $php
 *   The interpreter whose ini is wanted; NULL for _provision_site_local_php().
 *
 * @return string
 */
function _provision_site_local_php_ini($php = NULL) {
  if ($php === NULL || $php === '') {
    $php = _provision_site_local_php();
  }
  if (preg_match('#^(/opt/php[0-9]+)/bin/php$#', $php, $m) && is_file($m[1] . '/lib/php.ini')) {
    return $m[1] . '/lib/php.ini';
  }
  return '';
}

/**
 * Rebuild the Drupal 8+ service container and flush all caches.
 *
 * The D8+ analog of the D<8 'registry-rebuild' + cache-clear that the deploy,
 * verify and install paths run for older sites, and the body of the
 * hosting_tasks_extra 'Flush all caches' / 'Rebuild registry' tasks on D8+.
 *
 * D10+ is rebuilt by CORE ITSELF, in a subprocess with no Drush loaded:
 * platform/drupal/rebuild_d8plus.php runs drupal_rebuild() (the core/rebuild.php
 * path) as the site owner, from the docroot, under the same PHP that runs this
 * backend. Two facts decide that shape, both measured on a BOA box under
 * PHP 8:
 *
 * - A LOCKED D10/D11 platform and a running site-local Drush exclude each
 *   other: the lock de-types the abstract Symfony Console Output while
 *   StreamOutput stays typed, and swaps in a psr/log v1 overlay that modern
 *   Drush's Consolidation\Log\Logger is typed against v3 for -- so ANY
 *   vendor/drush/drush/drush.php invocation fatals at class load, whatever the
 *   exec bits say. The former chmod-only exec window opened the bits and
 *   nothing else; its 'cr' exited 255 into a task log that showed only the
 *   window's own EXEC/CMD/RELOCK lines. No chmod can bridge that.
 * - Aegir's Drush 8 must not be the compiler either: it binds psr/log v1 at
 *   preflight, its FULL bootstrap is for read-only introspection on a locked
 *   platform, and its container would carry Drush 8 service definitions.
 *
 * Core, patched to the same overlay the web serves in, loads on a locked
 * platform exactly as index.php does; on an unlocked (stock) platform it loads
 * as stock. Either way the compiled container is the web's own -- no
 * logger.drupaltodrush, no Drush command services -- so this is safe as the
 * LAST container write after any Drush-driven work in the stock state (the
 * deploy updatedb window, the D11+ site-install), and safe from verify,
 * install, a front-end task, or the developer account's unlock window. (The
 * deploy's in-process tail flushes once more after its window, under Aegir
 * Drush 8's read-only FULL bootstrap in the same patched state, as it has for
 * every Drupal 8+ deploy all along -- see _provision_drupal_site_local_updatedb();
 * the exclusion here is the stock-state compile, not that flush.)
 * D8/D9 keep Aegir Drush 8 'cache-rebuild', which still bootstraps them.
 *
 * Non-fatal by design: logs and continues, never drush_set_error() -- a cache
 * rebuild must not fail a deploy/verify/install/task. But never silent: a
 * subprocess that does not exit 0 is logged as a WARNING with its output
 * (the script reports a class-load fatal itself, independent of the
 * account's php.ini), so a rebuild that did not happen is visible in the
 * task log.
 *
 * Returns TRUE when the D10+ core rebuild completed and FALSE when it was
 * skipped or failed, so a task whose whole job is this rebuild never reports
 * success after the warning; NULL where no core rebuild applies (D7,
 * hostmaster, and D8/D9, which Aegir Drush 8 rebuilds).
 */
/**
 * Open (or restore) the platform lock's chmod window for the core rebuild.
 *
 * Without $restore: raise the dirs the lock holds at 0400 to the unlock's
 * own mode (_provision_open_mode(): group write in a tenant codebase alone)
 * and return their previous modes. With $restore (the array returned by the
 * opening call): put every dir back to the mode it had. Only dirs found at a
 * mode other than the window are touched, so an unlocked platform is left
 * alone. The verify runs as the account that owns
 * the platform, so no sudo is involved.
 */
function _provision_drupal_rebuild_lock_window($root, $restore = NULL) {
  $dirs = array(
    $root . '/vendor/drush',
    $root . '/../vendor/drush',
    $root . '/vendor/symfony/console/Input',
    $root . '/../vendor/symfony/console/Input',
    $root . '/vendor/symfony/console/Style',
    $root . '/../vendor/symfony/console/Style',
  );
  if (is_array($restore)) {
    foreach ($restore as $dir => $mode) {
      if (is_dir($dir)) {
        @chmod($dir, $mode);
      }
    }
    return array();
  }
  $previous = array();
  foreach ($dirs as $dir) {
    if (!is_dir($dir)) {
      continue;
    }
    $mode = fileperms($dir) & 07777;
    $open = _provision_open_mode($dir);
    if ($mode === $open) {
      continue;
    }
    if (@chmod($dir, $open)) {
      $previous[$dir] = $mode;
    }
  }
  if (!empty($previous)) {
    drush_log(dt('REBUILD/CORE/WINDOW @n locked vendor dir(s) opened for the rebuild subprocess', array('@n' => count($previous))), 'info');
  }
  return $previous;
}

function _provision_drupal_rebuild_d8plus() {
  // D7 and hostmaster have no D8+ container; nothing to rebuild here.
  if (provision_is_hostmaster_site() || drush_drupal_major_version() < 8) {
    return;
  }

  if (drush_drupal_major_version() >= 10) {
    // D10+: core's own rebuild in a Drush-free subprocess (see above).
    $root = d()->root;
    if (!is_file($root . '/core/includes/utility.inc')) {
      // A site context registered on the composer root rather than the
      // docroot (the verify post hook corrects this itself; other callers may
      // not have).
      $root = provision_auto_fix_platform_root($root);
    }
    return _provision_drupal_core_rebuild($root, d()->uri, TRUE);
  }
  else {
    // D8/D9: Aegir Drush 8 can bootstrap the site, so 'cache-rebuild' works.
    // provision_backend_invoke runs with integrate => TRUE, which replays a
    // child error into the parent's drush_get_error(); snapshot and restore the
    // error code so a cosmetic rebuild failure can never fail the caller (e.g.
    // the deploy's restore-dir / old-DB cleanup gated on !drush_get_error()).
    drush_log(dt('REBUILD/AEGIR/DRUSH Invoking cache-rebuild with Drush 8'), 'info');
    $pre_error = drush_get_context('DRUSH_ERROR_CODE', DRUSH_SUCCESS);
    provision_backend_invoke(d()->name, 'cache-rebuild');
    drush_set_context('DRUSH_ERROR_CODE', $pre_error);
  }
}

/**
 * Core's own rebuild of one Drupal 8+ site, in a Drush-free subprocess.
 *
 * @param string $root
 *   The site's docroot.
 * @param string $uri
 *   The site's URI (its sites/ directory name).
 * @param bool $site_env
 *   TRUE when $uri is the current site context: its cloaked credentials are
 *   exported to the subprocess, as before. FALSE for any other site of the
 *   platform: the environment is cleared instead, so the site's settings.php
 *   reads its own credentials and never inherits the current site's.
 * @param int $timeout
 *   Seconds the subprocess may run (coreutils timeout), 0 for no limit.
 *
 * @return bool
 *   TRUE when the rebuild completed.
 */
function _provision_drupal_core_rebuild($root, $uri, $site_env, $timeout = 0) {
  $script = dirname(__FILE__) . '/drupal/rebuild_d8plus.php';
  // The interpreter this backend runs under is the account's pinned CLI
  // PHP, the one every site-local tool of this account runs under too.
  $php = (defined('PHP_BINARY') && PHP_BINARY !== '' && is_executable(PHP_BINARY)) ? PHP_BINARY : 'php';

  if (!is_file($script) || !is_file($root . '/core/includes/utility.inc') || $uri === '') {
    drush_log(dt('REBUILD/CORE/SKIP no core rebuild possible for @uri (script @script, docroot @root); container and caches left to the next request', array('@uri' => $uri, '@script' => $script, '@root' => $root)), 'warning');
    return FALSE;
  }

  drush_log(dt('REBUILD/CORE/CMD @php rebuild_d8plus.php @root @uri (core drupal_rebuild, no Drush)', array('@php' => $php, '@root' => $root, '@uri' => $uri)), 'info');
  // Cloaked credentials reach the subprocess only through the real
  // environment; harmless when credentials are not cloaked. Every argument
  // is passed through the sprintf form, which escapeshellarg()s each one;
  // stderr is captured with stdout by drush_shell_exec().
  // The compile needs the locked vendor dirs readable: a contrib compiler
  // pass that reflects every service class (symfony_mailer's MailerPass)
  // autoloads a module's Drush command class, whose parent lives under
  // vendor/drush -- unreadable while the platform lock holds it at 0400,
  // so the whole rebuild failed on any platform shipping such a module
  // (Varbase). Open the lock's own window for the subprocess and put the
  // modes back exactly as found.
  $window = _provision_drupal_rebuild_lock_window($root);
  // Never an inherited value: prepare exports only the options the site
  // context carries, so clear first.
  provision_clear_environment_subprocess();
  if ($site_env) {
    provision_prepare_environment_subprocess();
  }
  if ($timeout > 0 && is_executable('/usr/bin/timeout')) {
    $ok = drush_shell_cd_and_exec($root, '%s %s %s %s %s %s', '/usr/bin/timeout', $timeout, $php, $script, $root, $uri);
  }
  else {
    $ok = drush_shell_cd_and_exec($root, '%s %s %s %s', $php, $script, $root, $uri);
  }
  provision_clear_environment_subprocess();
  _provision_drupal_rebuild_lock_window($root, $window);
  $output = drush_shell_exec_output();
  if ($ok) {
    foreach ($output as $line) {
      drush_log($line, 'notice');
    }
    drush_log(dt('REBUILD/CORE/OK service container and caches rebuilt for @uri', array('@uri' => $uri)), 'ok');
    return TRUE;
  }
  drush_log(dt('REBUILD/CORE/FAIL the core rebuild for @uri did not complete; container and caches left to the next request', array('@uri' => $uri)), 'warning');
  foreach ($output as $line) {
    drush_log($line, 'warning');
  }
  return FALSE;
}

/**
 * Rebuild every Drupal 8+ site of a platform whose lock was just closed.
 *
 * Called by provision_lock_drush_local_vnd() when the lock closes a window an
 * earlier task opened (see _provision_drush_local_unlocked_here()). While the
 * platform was unlocked, the account's own site-local Drush could compile the
 * container of any of its sites, and a container compiled by Drush carries its
 * Drush-only logger (logger.drupaltodrush). Once the lock makes vendor/drush
 * unreadable again, that site fails every request that writes a log entry --
 * a 404 is enough -- until its next Verify. Core's own rebuild of each site,
 * now in the locked (and on 10+ patched) state the web serves, is the last
 * container write, so none of them is left on a Drush-compiled container.
 *
 * Non-fatal like the single-site rebuild: every outcome is logged, nothing
 * fails the task. The sites are the sites/ subdirectories with a settings.php
 * (neither 'default' nor a symlink) whose site alias points at this platform,
 * so a directory left behind by an interrupted delete or migrate is skipped.
 * Each rebuild may run for five minutes at most, so one hung site cannot hold
 * the lock's vendor window open.
 *
 * @param string $root
 *   The platform docroot.
 */
function _provision_drupal_rebuild_platform_sites($root) {
  if (!is_file($root . '/core/includes/utility.inc')) {
    $root = provision_auto_fix_platform_root($root);
  }
  $real_root = realpath($root);
  $sites = array();
  $dir = @opendir($root . '/sites');
  if ($dir === FALSE) {
    drush_log(dt('REBUILD/RELOCK/SKIP no sites directory in @root', array('@root' => $root)), 'warning');
    return;
  }
  while (FALSE !== ($subdir = readdir($dir))) {
    if ($subdir == '.' || $subdir == '..' || $subdir == 'default' || $subdir == 'all') {
      continue;
    }
    $path = $root . '/sites/' . $subdir;
    if (is_link($path) || !is_file($path . '/settings.php')) {
      continue;
    }
    $record = drush_sitealias_get_record('@' . $subdir);
    $alias_root = (!empty($record['root'])) ? realpath($record['root']) : FALSE;
    if ($alias_root === FALSE || $alias_root !== $real_root) {
      drush_log(dt('REBUILD/RELOCK/SKIP sites/@dir has no site alias on this platform', array('@dir' => $subdir)), 'notice');
      continue;
    }
    $sites[] = $subdir;
  }
  closedir($dir);
  sort($sites);
  if (empty($sites)) {
    drush_log(dt('REBUILD/RELOCK/NONE the lock closed an earlier Unlock window in @root; no site to rebuild', array('@root' => $root)), 'info');
    return;
  }
  drush_log(dt('REBUILD/RELOCK/START the lock closed an earlier Unlock window in @root; core rebuild of its @n site(s), so none keeps a container compiled by site-local Drush', array('@root' => $root, '@n' => count($sites))), 'ok');
  $current = (d()->type == 'site') ? d()->uri : '';
  $done = 0;
  foreach ($sites as $uri) {
    if (_provision_drupal_core_rebuild($root, $uri, ($uri === $current), 300)) {
      $done++;
    }
  }
  drush_log(dt('REBUILD/RELOCK/DONE @done of @n site(s) rebuilt in @root', array('@done' => $done, '@n' => count($sites), '@root' => $root)), ($done == count($sites)) ? 'ok' : 'warning');
}

/**
 * Clear the Update module's stale fetch-task tracker after a DB import.
 *
 * Drupal 8+ tracks "a release-history fetch is already queued for project X"
 * in the non-expirable {key_value} collection 'update_fetch_task'. The row is
 * only ever cleared by UpdateProcessor::processFetchTask(), which runs solely
 * when the matching 'update_fetch_tasks' queue item is processed. A clone or
 * migrate restores the durable {key_value} rows but does not preserve the
 * transient queue in lockstep, leaving tracker rows with no queue item.
 * Because UpdateProcessor::createFetchTask() refuses to enqueue when a row
 * exists, the site is then permanently stuck on "No available releases found",
 * with no recovery via cron or the manual check (refreshUpdateData() deletes
 * the available-releases data but never touches this collection).
 *
 * Upstream (still open): https://www.drupal.org/project/drupal/issues/2920285
 *
 * Drupal 7 kept the same tracker in the {cache_update} cache bin, which our
 * deploy already wipes, so this only affects D8+ sites.
 *
 * This is the Drupal-native equivalent of the documented workaround
 * (DELETE FROM key_value WHERE collection = 'update_fetch_task') and is safe
 * to run on every deploy: the next update-status check simply re-fetches.
 *
 * Callers must invoke this from each updatedb branch, right after updatedb and
 * BEFORE the site-local Drush is re-locked: provision_lock_drush_local_vnd()
 * chmods vendor/drush to 0400, after which the is_executable() gate below would
 * fail and the D10+ clear would silently skip. Failure is non-fatal by design
 * (logging only, never drush_set_error) — a cosmetic update-status reset must
 * never fail a deploy.
 *
 * Lives here, not in deploy.provision.inc: Drush loads a platform/<command>.provision.inc
 * only for that command, and the site-local updatedb window below runs from
 * provision-update too (measured: a fatal on the undefined function there).
 */
function _provision_drupal_clear_update_fetch_tasks() {
  // D7 and hostmaster have no {key_value} table; nothing to clear. A
  // non-hostmaster D7 site reaches the callers below, so this guard is required.
  if (provision_is_hostmaster_site() || drush_drupal_major_version() < 8) {
    return;
  }

  // Drupal-native equivalent of the SQL workaround. Double-quoted so "\\Drupal"
  // collapses to the literal "\Drupal"; the single quotes around the collection
  // name are safe inside a double-quoted PHP string.
  $php = "\\Drupal::keyValue('update_fetch_task')->deleteAll();";

  if (drush_drupal_major_version() >= 10) {
    // D10+: site-local Drush only. Never use Aegir Drush 8 / @alias on D10+.
    // Aliases were already converted in the updatedb branch (site:alias-convert)
    // before this helper is called, so the site-local alias resolves.
    $appRoot = findAppRoot(d()->root);
    // A codebase with Drush 15 (core's dr) or no Drush at all: the documented
    // SQL delete, through provision's own database service, with no command
    // line, so it runs the same locked or not.
    $cli = _provision_codebase_cli($appRoot, d()->root);
    if ($cli['kind'] !== 'drush') {
      _provision_drupal_clear_update_fetch_tasks_sql();
      return;
    }
    $drushAbsolutePath = $appRoot . '/vendor/drush/drush/drush.php';
    if (is_executable($drushAbsolutePath)) {
      // SECURITY: $appRoot/$uri derive from the alias context;
      // _provision_site_local_drush_cmd() escapes every argument ($php is a
      // fixed literal). No extra args are passed to drush_shell_cd_and_exec(),
      // so the command is NOT run through sprintf() (no '%' hazard). Absolute
      // --root/--uri instead of the @alias
      // form: alias resolution redispatches through a shell where the
      // parenthesised eval payload broke parsing (observed as a /bin/dash
      // syntax error in the restore deploy), so the clear silently never ran;
      // the option form executes in-process, same convention as the pm:list /
      // pm:uninstall calls.
      drush_log(dt('UPDFETCH/LOCAL/DRUSH/CMD vendor/drush/drush/drush.php ev (clear update_fetch_task) --root=@root --uri=@uri', array('@root' => d()->root, '@uri' => d()->uri)), 'info');
      // Cloaked credentials reach the site-local Drush only through the real
      // environment; harmless when credentials are not cloaked.
      provision_prepare_environment_subprocess();
      drush_shell_cd_and_exec($appRoot, _provision_site_local_drush_cmd(array('ev', $php, '--root=' . (string) d()->root, '--uri=' . (string) d()->uri)));
      provision_clear_environment_subprocess();
      foreach (drush_shell_exec_output() as $line) {
        drush_log($line, 'notice');
      }
    }
    else {
      // Degraded codebase (no site-local Drush). Do not fall back to @alias /
      // Aegir Drush 8 on D10+, per platform policy; log and skip. The documented
      // manual SQL workaround still applies.
      drush_log(dt('UPDFETCH/LOCAL/DRUSH/SKIP site-local Drush not executable at @path; update_fetch_task left untouched', array('@path' => $drushAbsolutePath)), 'warning');
    }
  }
  else {
    // D8/D9: Aegir Drush 8 is acceptable. provision_backend_invoke passes the
    // eval string as a command argument via the Drush backend, so no manual
    // shell escaping is required here. That invoke runs with integrate => TRUE,
    // which replays a child error into the parent's drush_get_error(); the
    // deploy's restore-dir/old-DB cleanup is gated on !drush_get_error(), so a
    // failed cosmetic clear could otherwise fail the deploy and leak the old
    // database. Snapshot and restore the error code so this can never happen.
    drush_log(dt('UPDFETCH/AEGIR/DRUSH Invoking ev (clear update_fetch_task) with Drush 8'), 'info');
    $pre_error = drush_get_context('DRUSH_ERROR_CODE', DRUSH_SUCCESS);
    provision_backend_invoke(d()->name, 'ev', array($php));
    drush_set_context('DRUSH_ERROR_CODE', $pre_error);
  }
}

/**
 * Clear the Update module's fetch tasks with SQL, for a Drupal 10+ codebase
 * whose command line is core's dr or none.
 *
 * The documented workaround of the fetch-task deadlock
 * (https://www.drupal.org/project/drupal/issues/2920285): the key_value rows
 * of collection update_fetch_task deleted in the site's own database, through
 * provision's db service as _provision_drupal_note_maintenance_left() reads
 * it. A site whose tables carry a prefix has no plain key_value table; the
 * query then fails and the clear is skipped with a warning, never guessed.
 * Non-fatal by design, as the Drush path: a cosmetic reset never fails a
 * deploy.
 *
 * @return bool
 *   TRUE when the delete ran.
 */
function _provision_drupal_clear_update_fetch_tasks_sql() {
  $db = (string) drush_get_option('db_name', '', 'site');
  if ($db === '') {
    $db = (string) drush_get_option('db_name', '');
  }
  if ($db === '' || !preg_match('/^[A-Za-z0-9_]+$/', $db)) {
    drush_log(dt('UPDFETCH/SQL/SKIP no database name for this site; update_fetch_task left untouched'), 'warning');
    return FALSE;
  }
  $done = FALSE;
  $error = '';
  $service = d()->service('db');
  // A session opened quietly first: a refused connect inside query() sets an
  // error that reaches the panel's task at once as a backend packet, which
  // nothing here can take back, and this clear must never fail a task.
  if (property_exists($service, 'conn') && is_null($service->conn) && !$service->connect(TRUE)) {
    drush_log(dt('UPDFETCH/SQL/SKIP no database session for @db (the connect was refused); update_fetch_task left untouched', array('@db' => $db)), 'warning');
    return FALSE;
  }
  // The db service logs a failed query itself and returns FALSE: kept out of
  // the task's verdict, as the Drupal 8/9 clear does.
  $pre_error = drush_get_context('DRUSH_ERROR_CODE', DRUSH_SUCCESS);
  try {
    $result = $service->query("DELETE FROM `" . $db . "`.key_value WHERE collection = 'update_fetch_task'");
    $done = ($result !== FALSE && $result !== NULL);
  }
  catch (Exception $e) {
    $error = $e->getMessage();
  }
  drush_set_context('DRUSH_ERROR_CODE', $pre_error);
  if ($done) {
    drush_log(dt('UPDFETCH/SQL key_value rows of update_fetch_task deleted in @db (no command line)', array('@db' => $db)), 'info');
    return TRUE;
  }
  drush_log(dt('UPDFETCH/SQL/SKIP the delete of update_fetch_task in @db did not run@why; update_fetch_task left untouched', array(
    '@db' => $db,
    '@why' => ($error !== '') ? ' (' . $error . ')' : '',
  )), 'warning');
  return FALSE;
}

/**
 * Say so when updates that did not finish left the site in maintenance mode.
 *
 * A Drupal 8 or newer site's own Drush switches maintenance mode on for
 * updatedb and off at its end. A run that dies in between leaves it on, the
 * site answers every visitor with its maintenance page, and nothing in a
 * deploy switches it off: the offline switch of a task is settings.php's,
 * another thing. A half-updated site is not opened here either. The log names
 * the state and the command that ends it once the updates are applied.
 *
 * The state is read from the site's own database through the db service,
 * never through the Drush that just failed, and compared as text: a row a
 * site can write is not unserialized.
 *
 * @param string $tag
 *   The log prefix of the calling task (DEPLOY).
 *
 * @return bool
 *   TRUE when the warning was logged.
 */
function _provision_drupal_note_maintenance_left($tag = 'DEPLOY') {
  $db = (string) drush_get_option('db_name', '');
  if ($db === '' || !preg_match('/^[A-Za-z0-9_]+$/', $db)) {
    return FALSE;
  }
  $value = FALSE;
  try {
    $result = d()->service('db')->query("SELECT value FROM `" . $db . "`.key_value WHERE collection = 'state' AND name = 'system.maintenance_mode'");
    if ($result) {
      $value = $result->fetchColumn();
    }
  }
  catch (Exception $e) {
    $value = FALSE;
  }
  if (!in_array($value, array('b:1;', 'i:1;', 's:1:"1";'), TRUE)) {
    return FALSE;
  }
  // Drush 15 under core's dr has maint:disable, no maint:set.
  $cli = _provision_codebase_cli(findAppRoot(d()->root), d()->root);
  $open = ($cli['kind'] === 'dr') ? "core's dr: maint:disable" : "the site's own Drush: maint:set 0";
  drush_log(dt('@p the site is left in Drupal\'s maintenance mode: the update run switched it on and ended before switching it off, so visitors get "Site under maintenance". It stays closed while database updates are pending; once they are applied, open it with @open', array('@p' => $tag . '9/LOCAL/DRUSH/MAINT', '@open' => $open)), 'warning');
  return TRUE;
}

/**
 * How a site-local updatedb run ended, read from its exit and its output.
 *
 * Drush checks Drupal's requirements before it updates, prints each one that
 * failed as an [error] row and asks whether to continue; --yes answers that
 * and the updates then run. Those rows judge the site (an extension that
 * does not allow this core, a module core no longer ships), not the update
 * run: a run that went on to a [success] row, with no error row after the
 * question, applied every pending update. Any other run with a [preflight]
 * or [error] row, or a non-zero exit, did not complete.
 *
 * @param bool $result
 *   TRUE on exit 0.
 * @param array $output
 *   The run's output lines.
 *
 * @return string
 *   'complete'; 'requirements' when it completed after requirements errors;
 *   'failed'.
 */
function _provision_site_local_updatedb_verdict($result, array $output) {
  if (!$result) {
    return 'failed';
  }
  if (!preg_match('/\[(preflight|error)\]/i', implode("\n", $output))) {
    return 'complete';
  }
  $asked = FALSE;
  foreach ($output as $index => $line) {
    if (strpos((string) $line, 'Requirements check reports errors') !== FALSE) {
      $asked = $index;
      break;
    }
  }
  if ($asked === FALSE) {
    return 'failed';
  }
  $head = implode("\n", array_slice($output, 0, $asked));
  $tail = implode("\n", array_slice($output, $asked + 1));
  if (preg_match('/\[preflight\]/i', $head)
    || preg_match('/\[(preflight|error)\]/i', $tail)
    || !preg_match('/\[success\]/i', $tail)) {
    return 'failed';
  }
  return 'requirements';
}

/**
 * How a dr updatedb run ended (Drush 15 under core's dr), from its exit and
 * its output.
 *
 * Measured on a BOA box (Drupal 12.0.0-beta2, Drush 15.x-dev, updatedb
 * --no-interaction): updates applied end with "[OK] Finished performing
 * updates." and none pending with "[OK] No database updates required.", both
 * on exit 0; an update that throws ends with "[ERROR] Update aborted by: ..."
 * on exit 1; Drupal's requirements check reporting errors ends with "[ERROR]
 * Requirements check reports errors. Resolve them and run updatedb again." on
 * exit 1, and no update runs (Drush below 15 went on after --yes); a site dr
 * did not boot answers 'Command "updatedb" is not defined.' on exit 1. A run
 * is complete only on exit 0 with its [OK] line and no [error] row.
 *
 * @param bool $result
 *   TRUE on exit 0.
 * @param array $output
 *   The run's output lines.
 *
 * @return string
 *   'complete'; 'stopped' when Drupal's requirements check stopped it before
 *   any update; 'boot' when dr did not boot the site; 'failed'.
 */
function _provision_site_local_dr_updatedb_verdict($result, array $output) {
  $text = implode("\n", $output);
  if (preg_match('/Command "[^"]*" is not defined/', $text)) {
    return 'boot';
  }
  if (strpos($text, 'Requirements check reports errors') !== FALSE) {
    return 'stopped';
  }
  if ($result
    && preg_match('/\[OK\] (Finished performing updates|No database updates required)/', $text)
    && !preg_match('/\[(error|preflight)\]/i', $text)) {
    return 'complete';
  }
  return 'failed';
}

/**
 * The database update window for a Drupal 10+ codebase that runs Drush 15
 * under core's dr (_provision_codebase_cli() kind 'dr').
 *
 * The same window as the site-local Drush one below, step for step and with
 * the same step numbers in its markers (DEPLOY2 .. DEPLOY10, UPDATE2 ..
 * UPDATE10), so every caller reads it the same way: a real unlock when the
 * codebase cannot run its CLI at rest (dr exits 255 there), the start check
 * (dr --version), dr updatedb for this site, the Update module's fetch-task
 * clear, a real re-lock, then core's own container rebuild as the window's
 * last write. Its own verdict (_provision_site_local_dr_updatedb_verdict())
 * tells an update that failed from Drupal's requirements check, which with
 * Drush 15 stops every update. The remedy it names is a new build and a
 * Migrate, whose deploy runs the updates.
 *
 * @param string $tag
 *   The marker prefix ('DEPLOY' or 'UPDATE'), already cleaned.
 * @param string $appRoot
 *   The codebase root.
 * @param array $cli
 *   _provision_codebase_cli() of this codebase.
 *
 * @return bool|null
 *   As _provision_drupal_site_local_updatedb().
 */
function _provision_drupal_site_local_updatedb_dr($tag, $appRoot, array $cli) {
  drush_log(dt('@p @why (@dr)', array('@p' => $tag . '3/LOCAL/DR/CHECK', '@why' => $cli['why'], '@dr' => $cli['dr'])), 'info');
  // The site's folder is sites/<uri>, chosen through the environment: a uri
  // that could leave sites/ never gets there.
  if (!preg_match('/^[A-Za-z0-9][A-Za-z0-9._\-]*$/', (string) d()->uri)) {
    drush_log(dt('@p updatedb skipped: the site uri @uri cannot name a folder under sites/; the database updates were not applied', array('@p' => $tag . '4b/LOCAL/DR/SKIP', '@uri' => d()->uri)), 'warning');
    _provision_drupal_clear_update_fetch_tasks();
    _provision_drupal_rebuild_d8plus();
    return NULL;
  }

  $unlocked_here = FALSE;
  if (_provision_site_local_drush_runnable(d()->root) === '') {
    drush_log(dt('@p with provision_unlock_drush_local_vnd (core\'s dr does not run on a locked codebase)', array('@p' => $tag . '2/LOCAL/DR/UNLOCK')), 'info');
    if (!provision_unlock_drush_local_vnd()) {
      drush_log(dt('@p updatedb skipped: the unlock could not restore the genuine psr/log in this codebase (see the PSR/LOG lines), and core\'s dr does not start against the Aegir overlay; the database updates were not applied', array('@p' => $tag . '2b/LOCAL/DR/SKIP')), 'warning');
      drush_log(dt('@p with provision_lock_drush_local_vnd', array('@p' => $tag . '2c/LOCAL/DR/LOCK')), 'info');
      provision_lock_drush_local_vnd();
      _provision_drupal_clear_update_fetch_tasks();
      _provision_drupal_rebuild_d8plus();
      return NULL;
    }
    $unlocked_here = TRUE;
  }

  if (_provision_site_local_drush_runnable(d()->root) === '') {
    // Unlocked and still not open and stock: no dr starts here.
    drush_log(dt('@p updatedb skipped: core\'s dr cannot run in @root even after the unlock (its console folders or core files are not as their packages ship them); the database updates were not applied', array('@p' => $tag . '4b/LOCAL/DR/SKIP', '@root' => $appRoot)), 'warning');
    _provision_drupal_clear_update_fetch_tasks();
    if ($unlocked_here) {
      drush_log(dt('@p with provision_lock_drush_local_vnd', array('@p' => $tag . '5/LOCAL/DR/LOCK')), 'info');
      provision_lock_drush_local_vnd();
    }
    _provision_drupal_rebuild_d8plus();
    return NULL;
  }

  // The start check: dr --version needs no site, and names Drupal.
  drush_log(dt('@p dr --version in @root', array('@p' => $tag . '6/LOCAL/DR/CMD', '@root' => d()->root)), 'info');
  $start = _provision_site_local_drush_start($appRoot, d()->root);
  drush_log($tag . '7/LOCAL/DR/VERSION ' . $start['line']);
  drush_set_option('provision_site_local_drush_started', (bool) $start['started']);
  if (!$start['started'] && !_provision_site_local_drush_checked(d()->root)) {
    drush_log(_provision_site_local_drush_dead_text($tag . '8/LOCAL/DR/DEAD', $appRoot, $start['line'], 'dr'), 'warning');
  }
  _provision_site_local_drush_checked(d()->root, TRUE);

  drush_log(dt('@p dr --url=https://@uri updatedb --no-interaction in @root (DRUPAL_DEV_SITE_PATH=sites/@uri)', array('@p' => $tag . '9/LOCAL/DR/CMD', '@uri' => d()->uri, '@root' => d()->root)), 'info');
  $run = _provision_site_local_dr_run($cli['dr'], array('updatedb', '--no-interaction'));
  $output = $run['output'];
  $verdict = _provision_site_local_dr_updatedb_verdict($run['ok'], $output);
  // Kept, with the kind, for the strict move's error
  // (drush_provision_drupal_post_provision_deploy()). Process scope.
  drush_set_option('provision_site_local_updatedb_verdict', $verdict);
  drush_set_option('provision_site_local_cli_kind', 'dr');
  $complete = ($verdict === 'complete');
  $last = count($output) - 1;
  foreach ($output as $index => $line) {
    if (trim((string) $line) === '') {
      continue;
    }
    drush_log($line, ($complete && $index == $last) ? 'success' : 'notice');
  }
  if ($complete) {
    drush_log(dt('@p updatedb ran to completion', array('@p' => $tag . '9/LOCAL/DR/DONE')), 'success');
  }
  else {
    $texts = array(
      'stopped' => "@p updatedb stopped at Drupal's requirements check (the [error] lines above) before running any update, so every pending database update still waits. Resolve what those lines name in the codebase, build it again and move the site onto that build with Migrate: its deploy runs the database updates.",
      'boot' => "@p core's dr did not start Drupal for this site (the 'is not defined' line above): no database update ran. Check the site's settings.php and database, then Migrate the site again: its deploy runs the database updates.",
      'failed' => "@p updatedb did not run to completion (see the lines above): an update failed and the ones after it still wait. Fix it in the codebase, build it again and move the site onto that build with Migrate: its deploy runs the database updates.",
    );
    drush_log(dt($texts[isset($texts[$verdict]) ? $verdict : 'failed'], array('@p' => $tag . '9/LOCAL/DR/FAIL')), 'warning');
  }
  _provision_drupal_clear_update_fetch_tasks();
  if ($unlocked_here) {
    drush_log(dt('@p with provision_lock_drush_local_vnd', array('@p' => $tag . '10/LOCAL/DR/LOCK')), 'info');
    provision_lock_drush_local_vnd();
  }
  _provision_drupal_rebuild_d8plus();
  return $complete;
}

/**
 * Apply a Drupal 10+ site's pending database updates with its site-local Drush.
 *
 * The one updatedb window for Drupal 10+, shared by the deploy and the
 * provision-update task so both take the same proven path. updatedb needs the
 * site-local Drush RUNNING, and on a LOCKED D10/D11 platform no site-local
 * Drush loads under PHP 8: the lock de-types the abstract Symfony Console
 * Output against the still-typed StreamOutput and overlays psr/log v1 under a
 * Drush typed for v3, so any vendor/drush/drush/drush.php fatals at class load
 * whatever the exec bits say. Measured on a BOA box: the chmod-only window
 * this replaced logged an empty DEPLOY7 version line and no updatedb output on
 * every D11 migrate and restore, i.e. the schema updates never ran. So: a
 * REAL unlock (patches reverted, psr/log v3 back, exec bits) when the platform
 * is locked or partially locked, the site-local Drush work addressed by
 * --root/--uri on the backend's own interpreter and ini (the @alias form
 * depends on a yml alias that may not exist yet; a site whose alias was
 * missing answered "[preflight] The alias ... could not be found" and skipped
 * every schema update with the task still SUCCESSFUL), the Update-module
 * fetch-task clear while that Drush still runs, a REAL re-lock, and only THEN
 * the container rebuild -- core's own, Drush-free, in
 * _provision_drupal_rebuild_d8plus() -- as the last write of this window: the
 * container the site-local updatedb compiled in the stock state carries the
 * site-local Drush's tagged logger.drupaltodrush, which the patched web cannot
 * resolve, and must never stay the one the web serves. The deploy's own
 * in-process FULL bootstrap flushes once more after this window, in the same
 * patched state Aegir's Drush 8 has bootstrapped Drupal 8+ sites in all along,
 * and the site verify that follows a clone or migrate rebuilds by core again;
 * so within the window the core rebuild is the last write, and for the whole
 * task the last write is always a patched-state one. A platform found unlocked
 * with its site-local Drush executable is left unlocked, as it was found (the
 * trailing site verify re-locks it as it always did); one found unlocked with
 * NO executable site-local Drush is handled like a locked one, unlocked and
 * re-locked to the at-rest posture around the skip, as the deploy always has.
 *
 * Aegir's own Drush 8 is never the fallback: it is version-mismatched for
 * D10+ and must not run updatedb or compile a container there (its FULL
 * bootstrap is for read-only introspection on a locked platform only).
 * Drupal 6/7/8/9 keep Aegir Drush 8 for updatedb, the version-matched Drush
 * that bootstraps them fine; the callers branch before calling this.
 *
 * @param string $tag
 *   The prefix of the log markers: 'DEPLOY' from the deploy (DEPLOY2 ..
 *   DEPLOY10, the lines operators grep task logs for), 'UPDATE' from the
 *   provision-update task.
 *
 * @return bool|null
 *   TRUE when updatedb ran to completion; FALSE when it ran but did not
 *   complete, or completed after Drupal's requirements check reported errors
 *   (the warning naming which is logged here, and the caches are still
 *   rebuilt); NULL when it did not run at all: no site-local updatedb applies
 *   (hostmaster, Drupal below 10), no executable site-local Drush even
 *   after the unlock (the 4b/LOCAL/DRUSH/SKIP warning is logged here), or an
 *   unlock that could not restore the genuine psr/log (2b/LOCAL/DRUSH/SKIP,
 *   after the PSR/LOG lines). A task
 *   that exists to apply the updates fails on anything but TRUE; the deploy
 *   goes on either way and skips only the steps that need a window that ran.
 */
function _provision_drupal_site_local_updatedb($tag = 'DEPLOY') {
  if (provision_is_hostmaster_site() || drush_drupal_major_version() < 10) {
    return NULL;
  }
  $tag = preg_replace('/[^A-Z0-9]/', '', strtoupper((string) $tag));
  if ($tag === '') {
    $tag = 'DEPLOY';
  }

  // Find The App Root Directory
  $appRoot = findAppRoot(d()->root);

  // A Drush 15 codebase has no drush.php: its updates run under core's dr,
  // in a window of the same shape (_provision_drupal_site_local_updatedb_dr()).
  // Every other codebase takes the site-local Drush path below unchanged.
  $cli = _provision_codebase_cli($appRoot, d()->root);
  if ($cli['kind'] === 'dr') {
    return _provision_drupal_site_local_updatedb_dr($tag, $appRoot, $cli);
  }

  // Define Local Drush Path
  $drushPath = 'vendor/drush/drush/drush.php';

  // Check If The Local Drush Exists And Is Executable
  $drushAbsolutePath = $appRoot . '/' . $drushPath;
  drush_log(dt('@p Path @path', array('@p' => $tag . '3/LOCAL/DRUSH/CHECK', '@path' => $drushAbsolutePath)), 'info');

  provision_check_codebase_status();
  $unlocked_here = FALSE;
  if (d()->isConsolePatched || !d()->isCoreStock || !is_executable($drushAbsolutePath)) {
    drush_log(dt('@p with provision_unlock_drush_local_vnd (no site-local Drush runs on a locked platform)', array('@p' => $tag . '2/LOCAL/DRUSH/UNLOCK')), 'info');
    if (!provision_unlock_drush_local_vnd()) {
      // The genuine psr/log could not be put back (the PSR/LOG lines say
      // why): no site-local Drush starts against the overlay, so this is
      // the same degraded path as a missing site-local Drush -- warn, keep
      // the at-rest posture, rebuild by core, never run it into the fatal.
      drush_log(dt('@p updatedb skipped: the unlock could not restore the genuine psr/log in this codebase (see the PSR/LOG lines) and no site-local Drush starts against the Aegir overlay; apply the DB update manually', array('@p' => $tag . '2b/LOCAL/DRUSH/SKIP')), 'warning');
      drush_log(dt('@p with provision_lock_drush_local_vnd', array('@p' => $tag . '2c/LOCAL/DRUSH/LOCK')), 'info');
      provision_lock_drush_local_vnd();
      // Only after the re-lock: the unlock had already opened the exec bits,
      // and the helper's own executable test would otherwise send the
      // site-local Drush into the very fatal this branch avoids. Locked, it
      // logs its skip; the manual SQL workaround applies.
      _provision_drupal_clear_update_fetch_tasks();
      _provision_drupal_rebuild_d8plus();
      return NULL;
    }
    $unlocked_here = TRUE;
  }

  // The unlock brings a codebase with no Drush its first one
  // (_provision_require_site_local_drush()); a Drush 15 has no drush.php, so
  // a codebase read as having none is read again, and one that dr now runs is
  // locked back and handed to dr's own window, which opens and closes its own.
  if ($unlocked_here && $cli['kind'] === 'none') {
    $cli = _provision_codebase_cli($appRoot, d()->root);
    if ($cli['kind'] === 'dr') {
      drush_log(dt('@p with provision_lock_drush_local_vnd (the unlock brought a Drush that runs under core\'s dr)', array('@p' => $tag . '2d/LOCAL/DRUSH/LOCK')), 'info');
      provision_lock_drush_local_vnd();
      return _provision_drupal_site_local_updatedb_dr($tag, $appRoot, $cli);
    }
  }

  if (!is_executable($drushAbsolutePath)) {
    // Log The Useful Info
    drush_log(dt('@p 404 Not Found or is not executable at @drush_path', array('@p' => $tag . '4/LOCAL/DRUSH/CHECK', '@drush_path' => $drushAbsolutePath)), 'info');
    // D10+ with no executable site-local Drush. Do NOT fall back to Aegir
    // Drush 8 (see above). Skip with a warning; the schema update must be
    // applied manually (Unlock Local Drush, then 'vdrush @alias updb') or by
    // repairing the site-local Drush.
    if ($cli['kind'] === 'none') {
      // Nothing in this codebase runs updatedb: core alone has no such
      // command, and a Drush 15 runs only under core's dr. A Drush 15 that is
      // there needs what dr is missing (the reason names it), not drush/drush.
      $build = ($cli['version'] !== '' || is_dir($appRoot . '/vendor/drush/drush'))
        ? dt("Build it again so core's dr can start (the reason above names what is missing)")
        : dt('Build it again with drush/drush in the project');
      drush_log(dt('@p updatedb skipped: this codebase brings no command line that runs database updates (@why), and Aegir Drush 8 must not run updatedb on D10+; the database updates were not applied. @build and move the site onto that build with Migrate: its deploy runs the database updates.', array('@p' => $tag . '4b/LOCAL/DRUSH/SKIP', '@why' => $cli['why'], '@build' => $build)), 'warning');
    }
    else {
      drush_log(dt('@p updatedb skipped: site-local Drush not executable at @drush_path and Aegir Drush 8 must not run updatedb on D10+; apply the DB update manually', array('@p' => $tag . '4b/LOCAL/DRUSH/SKIP', '@drush_path' => $drushAbsolutePath)), 'warning');
    }
    // Break the Update-module fetch-task deadlock introduced by the DB
    // import (clone/migrate/restore). On this degraded D10+ path the
    // site-local Drush is not executable, so the helper logs and skips
    // (no Aegir Drush 8 fallback on D10+); the manual SQL workaround
    // still applies. See
    // https://www.drupal.org/project/drupal/issues/2920285
    _provision_drupal_clear_update_fetch_tasks();
    // Re-lock if we unlocked here (drush.php is genuinely missing, so
    // this restores the at-rest posture only).
    if ($unlocked_here) {
      drush_log(dt('@p with provision_lock_drush_local_vnd', array('@p' => $tag . '5/LOCAL/DRUSH/LOCK')), 'info');
      provision_lock_drush_local_vnd();
    }
    // The container and caches can still be rebuilt: core's own rebuild
    // needs no Drush at all. Non-fatal, never silent.
    _provision_drupal_rebuild_d8plus();
    return NULL;
  }

  // Log The Useful Info
  drush_log(dt('@p vendor/drush/drush/drush.php --version in @appRoot', array('@p' => $tag . '6/LOCAL/DRUSH/CMD', '@appRoot' => $appRoot)), 'info');
  // Check And Display Site-Local Drush Version (run by the backend's own
  // PHP, see _provision_site_local_drush_cmd()).
  $result = drush_shell_cd_and_exec($appRoot, _provision_site_local_drush_cmd(array('--version')));
  $version_lines = drush_shell_exec_output();
  $output = implode('', $version_lines);
  drush_log($tag . '7/LOCAL/DRUSH/VERSION ' . $output);
  // Whether the site-local Drush started at all. An executable Drush that
  // dies at start still gets updatedb run against it below and returns
  // FALSE, like an update that failed; a caller that fails on that verdict
  // (the strict deploy) reads this to name the right cause. Process scope,
  // never saved.
  drush_set_option('provision_site_local_drush_started', (bool) $result);
  // A Drush that is there and cannot start is the platform's state, not this
  // site's: it is named here once, with what ends it, before updatedb runs
  // into the same failure and the 9/LOCAL/DRUSH/FAIL line reports that. Only
  // a tree that can load its Drush gives that verdict: an unlock can end with
  // its console patch still in place (a refused revert), and no Drush starts
  // there, sound or not. A task names it once, whichever step runs it first.
  if (!$result && !_provision_site_local_drush_checked(d()->root)
    && _provision_site_local_drush_runnable(d()->root) !== '') {
    drush_log(_provision_site_local_drush_dead_text($tag . '8/LOCAL/DRUSH/DEAD', $appRoot, _provision_site_local_drush_line($version_lines, FALSE)), 'warning');
  }
  _provision_site_local_drush_checked(d()->root, TRUE);
  // Call The Drush updatedb Command with Site-Local Drush, addressed by
  // --root/--uri like the update_fetch_task clear and the install path's
  // user:login (see above).
  drush_log(dt('@p vendor/drush/drush/drush.php updatedb --root=@root --uri=@uri in @appRoot', array('@p' => $tag . '9/LOCAL/DRUSH/CMD', '@root' => d()->root, '@uri' => d()->uri, '@appRoot' => $appRoot)), 'info');
  // _provision_site_local_drush_cmd() escapes every argument before shell
  // interpolation; the (string) casts guard the PHP 8.1+
  // null-to-escapeshellarg deprecation.
  // Cloaked credentials reach the site-local Drush only through the real
  // environment; harmless when credentials are not cloaked.
  provision_prepare_environment_subprocess();
  $result = drush_shell_cd_and_exec($appRoot, _provision_site_local_drush_cmd(array('updatedb', '-y', '--root=' . (string) d()->root, '--uri=' . (string) d()->uri)));
  provision_clear_environment_subprocess();
  // drush_shell_cd_and_exec() returns TRUE on exit 0, and an exit 0 whose
  // output carries a [preflight] or [error] row did not complete either: one
  // verdict, taken before the lines are logged, so the last line is never
  // logged as a success right above the FAIL warning. Drush's requirements
  // check is told apart there: its rows fail the window as before, with a
  // warning that says the updates themselves ran.
  $output = drush_shell_exec_output();
  $verdict = _provision_site_local_updatedb_verdict($result, $output);
  // Kept for the strict move's error (drush_provision_drupal_post_provision_deploy()),
  // which says when only the requirements check failed.
  drush_set_option('provision_site_local_updatedb_verdict', $verdict);
  $complete = ($verdict === 'complete');
  foreach ($output as $index => $line) {
    if (!$complete) { // Log the entire error as a notice.
      $line_status = 'notice';
    }
    else { // Only log the last line as success.
      $line_status = $index+1 == count($output) ? 'success' : 'notice';
    }
    drush_log($line, $line_status);
  }
  // A schema update that did not run is never a notice: the task would
  // otherwise end SUCCESSFUL over a site whose database is behind its code.
  // Requirements errors are no notice either, but they leave no update
  // behind, and the warning must not send anyone to apply one by hand.
  if (!$complete) {
    $why = '@p updatedb did not run to completion (see the lines above); apply the pending database updates by hand';
    if ($verdict === 'requirements') {
      $why = "@p updatedb ran to completion after Drupal's requirements check reported errors (the [error] lines above): no database update is left to apply by hand, but resolve what those lines name, since update.php will not run until then";
    }
    drush_log(dt($why, array('@p' => $tag . '9/LOCAL/DRUSH/FAIL')), 'warning');
  }
  // Break the Update-module fetch-task deadlock introduced by the DB import
  // (clone/migrate/restore), while the site-local Drush still runs: the
  // re-lock below returns vendor/drush to 0400 and the patches, after which
  // no site-local Drush loads and the helper's is_executable() gate would
  // fail anyway. See _provision_drupal_clear_update_fetch_tasks() and
  // https://www.drupal.org/project/drupal/issues/2920285
  _provision_drupal_clear_update_fetch_tasks();
  // Re-lock if we unlocked here: patches re-applied, psr/log v1 overlay
  // back, vendor/drush 0400 -- the at-rest posture the web serves in.
  if ($unlocked_here) {
    drush_log(dt('@p with provision_lock_drush_local_vnd', array('@p' => $tag . '10/LOCAL/DRUSH/LOCK')), 'info');
    provision_lock_drush_local_vnd();
  }
  // Rebuild the D8+ service container and flush all caches, the analog of
  // the D<8 registry-rebuild -- by core itself, Drush-free, AFTER the
  // re-lock, so the stock-state container updatedb left behind never stays
  // the one the patched web serves (see the note above). Non-fatal, never
  // silent.
  _provision_drupal_rebuild_d8plus();
  return $complete;
}

function provision_drupal_find_sites() {
  $sites = array();
  if ($dir = opendir("./sites")) {
    while (FALSE !== ($subdir = readdir($dir))) {
      // skip internal directory pointers
      if ($subdir != '.' && $subdir != '..') {
        $file = "./sites/$subdir/settings.php";
        if (file_exists("$file") && ($subdir != 'default') && !is_link("./sites/$subdir")) {
          $sites[$subdir] = $file;
        }
      }
    }
    closedir($dir);
  }
  else {
    drush_log(dt("Cannot find sites directory"), 'error');
    $sites = FALSE;
  }
  return $sites;
}

/**
 * Retrieve a list of aliases for the curent site.
 */
function provision_drupal_find_aliases() {

  // Add platform root auto-discovery to avoid confusing
  // Composer based D8+ codebase root with Drupal real root.
  d()->root = provision_auto_fix_platform_root(d()->root);

  $aliases = array();
  if (d()->type === 'site') {
    if (drush_drupal_major_version() >= 7) {
      $config = new Provision_Config_Drupal_Alias_Store(d()->name);
      $aliases = $config->find();
    }
    else {
      if ($dir = opendir(d()->root . "/sites")) {
        while (FALSE !== ($subdir = readdir($dir))) {
          // skip internal directory pointers
          if ($subdir != '.' && $subdir != '..') {
            $path = d()->root . '/sites/' . $subdir;
            if (is_link($path)) {
              if (d()->uri === readlink($path)) {
                $aliases[] = $subdir;
              }
            }
          }
        }
        closedir($dir);
      }
    }
  }

  return $aliases;
}

/**
 * Create and remove symlinks for each of the possible domain aliases of an
 * existing site.
 */
function _provision_drupal_maintain_aliases() {

  // Add platform root auto-discovery to avoid confusing
  // Composer based D8+ codebase root with Drupal real root.
  d()->root = provision_auto_fix_platform_root(d()->root);

  if (d()->type === 'site') {
    if (drush_drupal_major_version() >= 7) {
      $config = new Provision_Config_Drupal_Alias_Store(d()->name);
      $config->maintain();
      $config->write();
      d()->service('http')->sync($config->filename());
    }
    else {
      _provision_drupal_delete_aliases();
      // Drupal 6 finds the site's directory by the request's host name. With
      // a redirection the vhost redirects every alias but the ones it still
      // serves: the target, and a dev, devel or nodns alias, which is never
      // redirected. Those need a link, or they answer with the default site.
      // Names compare as the panel stores aliases.
      $links = (array) d()->aliases;
      if (d()->redirection) {
        $target = strtolower(rtrim(trim(d()->redirection), '/'));
        $links = array();
        foreach ((array) d()->aliases as $alias) {
          if (strtolower(rtrim(trim($alias), '/')) === $target || preg_match("/\.(?:nodns|dev|devel)\./", $alias)) {
            $links[] = $alias;
          }
        }
      }
      foreach ($links as $alias) {
        if ($alias = trim($alias)) {
          provision_file()->symlink(d()->uri, d()->root . '/sites/' . str_replace('/', '.', $alias))
            ->succeed('Created symlink for alias @target')
            ->fail('Could not create symlink for alias @target');
          d()->service('http')->sync(d()->root . '/sites/' . $alias);
        }
      }
    }
  }
}

/**
 * Delete a list of aliases
 */
function _provision_drupal_delete_aliases() {

  // Add platform root auto-discovery to avoid confusing
  // Composer based D8+ codebase root with Drupal real root.
  d()->root = provision_auto_fix_platform_root(d()->root);

  if (d()->type === 'site') {
    if (drush_drupal_major_version() >= 7) {
        $config = new Provision_Config_Drupal_Alias_Store(d()->name);
        $config->delete();
        $config->write();
        d()->service('http')->sync($config->filename());
    }
    else {
      $aliases = provision_drupal_find_aliases();
      foreach ($aliases as $alias) {
        $path = d()->root . '/sites/' . $alias;
        provision_file()->unlink($path)
          ->succeed('Removed symlink for alias @path')
          ->fail('Could not remove symlink for alias @path');
        d()->service('http')->sync($path);
      }
    }
  }
}

function provision_find_packages() {
  // Load the version specific include files.
  drush_include_engine('drupal', 'packages', drush_drupal_major_version());

  $packages['base'] = _provision_find_packages('base');

  $packages['sites-all'] = _provision_find_packages('sites', 'all');

  // Create a package for the Drupal release
  $packages['base']['platforms'] = _provision_find_platforms();

  // Find install profiles.
  $profiles = _provision_find_profiles();
  drush_set_option('profiles', array_keys((array) $profiles), 'drupal');

  // Iterate through the install profiles, finding the profile specific packages
  foreach ($profiles as $profile => $info) {
    if (empty($info->version)) {
      $info->version = drush_drupal_version();
    }
    $packages['base']['profiles'][$profile] = $info;
    $packages['profiles'][$profile] =  _provision_find_packages('profiles', $profile);
  }

  return $packages;
}

function _provision_find_platforms() {
  return array(
    'drupal' => array(
    'short_name' => 'drupal', 'version' => drush_drupal_version(),
    'description' => dt("This platform is running @short_name @version", array('@short_name' => 'Drupal', '@version' => drush_drupal_version()))));
}

/**
 * A small helper function to reduce code duplication
 */
function _provision_find_packages($scope, $key = '') {
  $packages = array();
  $scope_text = ($key) ? "$scope/$key" : $scope;
  foreach (array('modules', 'themes') as $type) {
    $packages[$type] = array();
    $func = "_provision_drupal_find_$type";
    $result = $func($scope, $key);
    if (count($result)) {
      $packages[$type] = $result;
      drush_log(dt("Found !count !type in !scope",
        array('!count' => count($result),
        '!scope' => $scope_text, '!type' => $type)));
    }
  }
  return $packages;
}

/**
 * Map the system table to a packages multi-dimensional array component
 */
function provision_drupal_system_map() {
  // Load the version specific include files.
  drush_include_engine('drupal', 'packages');

  return _provision_drupal_system_map();
}

/**
 * The type an .info.yml file declares (module, theme, profile), or ''.
 *
 * Read as the platform's own discovery reads it, the case kept. From Drupal
 * 11.2 on it takes the parsed file's type key, and a file it cannot parse or
 * that names no type stops the discovery; before 11.2 it takes the first line
 * its pattern matches and skips a file none matches ('type : module', a value
 * on the next line). Either way such a file is no extension here.
 */
function _provision_drupal_info_type($filename) {
  $text = @file_get_contents($filename);
  if ($text === FALSE) {
    return '';
  }
  if (version_compare(drush_drupal_version(), '11.2', '>=')) {
    try {
      $info = \Symfony\Component\Yaml\Yaml::parse($text);
    }
    catch (Exception $e) {
      return '';
    }
    return (is_array($info) && isset($info['type']) && is_string($info['type'])) ? $info['type'] : '';
  }
  foreach (explode("\n", $text) as $line) {
    $m = array();
    if (preg_match('@^type:\s*(\'|")?(\w+)\1?\s*(?:\#.*)?$@', $line, $m)) {
      return $m[2];
    }
  }
  return '';
}

/**
 * The platform root a package scan's search paths start with.
 *
 * Backdrop's bootstrap leaves DRUSH_DRUPAL_ROOT empty, so its search paths
 * fall back to the selected root, then the context's; the same order here.
 */
function _provision_drupal_scan_root() {
  $root = drush_get_context('DRUSH_DRUPAL_ROOT');
  if (!is_string($root) || $root === '') {
    $root = drush_get_context('DRUSH_SELECTED_DRUPAL_ROOT');
  }
  if (!is_string($root) || $root === '') {
    $root = d()->root;
  }
  return is_string($root) ? $root : '';
}

/**
 * The origin of an extension's copy, in its core's order of precedence.
 *
 * The higher wins a name found twice, as the core's own discovery resolves
 * it. Every core puts the install profile at 1, sites/all at 2 and a site's
 * own folder at 5; a profile scope is the profile's whatever its path (a
 * core profile sits under core/). The root directory's modules and themes
 * folders differ: Drupal 8 and later run their copy over sites/all's (3),
 * Drupal 6 and 7 search them first, so every other copy wins over theirs (0),
 * and Backdrop runs theirs over a profile's (2; it searches no sites/all, and
 * a copy there keeps the place the scan's order gives it). Core's own folder
 * is 0.
 */
function _provision_drupal_origin($scope, $key, $filename) {
  if ($scope == 'profiles') {
    return 1;
  }
  if ($scope == 'sites') {
    return ($key == 'all') ? 2 : 5;
  }
  $root = _provision_drupal_scan_root();
  $prefix = rtrim($root, '/') . '/';
  $rel = (strpos($filename, $prefix) === 0) ? substr($filename, strlen($prefix)) : $filename;
  if (strpos($rel, 'core/') === 0) {
    return 0;
  }
  if (strpos($rel, 'sites/all/') === 0) {
    return 2;
  }
  if (drush_drupal_major_version() >= 8) {
    return 3;
  }
  if (provision_platform_is_backdrop($root)) {
    return 2;
  }
  return 0;
}

/**
 * Whether a Drupal 7 or Backdrop copy's .info names another core.
 *
 * Both cores keep the copy of a name they found first when a later search
 * folder's copy is made for another core (an old contrib copy of what core now
 * ships). Drupal 7 does so for modules and themes alike, by the core key;
 * Backdrop for themes, by the backdrop key: it lists modules by their file's
 * path, where no two copies meet, and the later one wins. Drupal 6 has no such
 * rule, and a file with no .info beside it takes part as it is.
 *
 * @param object $file
 *   The file found, with its filename and its name less the extension.
 * @param string $type
 *   'modules' or 'themes'.
 */
function _provision_drupal_names_other_core($file, $type) {
  if (provision_platform_is_backdrop(_provision_drupal_scan_root())) {
    if ($type != 'themes') {
      return FALSE;
    }
    $key = 'backdrop';
    $compatible = defined('BACKDROP_CORE_COMPATIBILITY') ? BACKDROP_CORE_COMPATIBILITY : '1.x';
  }
  elseif (drush_drupal_major_version() == 7) {
    $key = 'core';
    $compatible = defined('DRUPAL_CORE_COMPATIBILITY') ? DRUPAL_CORE_COMPATIBILITY : '7.x';
  }
  else {
    return FALSE;
  }
  $info_file = dirname($file->filename) . '/' . $file->name . '.info';
  if (!file_exists($info_file)) {
    return FALSE;
  }
  $info = _provision_drupal_parse_info_file($info_file);
  return isset($info[$key]) && $info[$key] != $compatible;
}

/**
 * Scan one search path of a Drupal 6, 7 or Backdrop scope, each copy tagged.
 *
 * Drupal 7 and Backdrop take a .module or .info file only when its name, the
 * file name less its extension, is a PHP function name (their
 * DRUPAL_PHP_FUNCTION_PATTERN), so a file such as Backdrop's simpletest
 * basis.tests.info is no extension there and is left out. Drupal 6 takes any
 * name. A theme sits in a folder of its own on all three, so a .info file
 * right in a themes folder is none. Backdrop looks for nothing inside its
 * special-purpose folders (css, js, templates and six more).
 *
 * A copy made for another core gets its origin below zero, the more so the
 * later its folder is searched: it wins over no other copy, as in its core,
 * and is kept where no other copy is found.
 *
 * @param string $type
 *   'modules' or 'themes'.
 *
 * @return array
 *   drush_scan_directory() file objects keyed by machine name, each with the
 *   origin _provision_drupal_origin() gives it.
 */
function _provision_drupal_scan_origin($scope, $key, $path, $type) {
  $skip = array('.', '..', 'CVS', '.svn');
  if (provision_platform_is_backdrop(_provision_drupal_scan_root())) {
    $skip = array_merge($skip, array('assets', 'css', 'scss', 'less', 'js', 'images', 'templates', 'node_modules', 'bower_components'));
  }
  $mask = ($type == 'themes') ? "/\.info$/" : "/\.module$/";
  $files = drush_scan_directory($path, $mask, $skip, 0, TRUE, 'name', ($type == 'themes') ? 1 : 0);
  $named = (drush_drupal_major_version() != 6);
  foreach ($files as $name => $file) {
    if ($named && !preg_match('/^[a-zA-Z_\x7f-\xff][a-zA-Z0-9_\x7f-\xff]*$/', $file->name)) {
      unset($files[$name]);
      continue;
    }
    $file->origin = _provision_drupal_origin($scope, $key, $file->filename);
    if (_provision_drupal_names_other_core($file, $type)) {
      $file->origin = -1 - $file->origin;
    }
  }
  return $files;
}

/**
 * Scan every search path of a Drupal 6, 7 or Backdrop scope.
 *
 * A name more than one path holds keeps the copy its core runs, by the origin
 * each copy is tagged with.
 *
 * @param string $type
 *   'modules' or 'themes'.
 */
function _provision_drupal_scan_paths($scope, $key, $type) {
  $lists = array();
  foreach (_provision_drupal_search_paths($scope, $key, $type) as $path) {
    $lists[] = _provision_drupal_scan_origin($scope, $key, $path, $type);
  }
  return _provision_drupal_merge_packages($lists);
}

/**
 * The origin a package scan tagged a package copy with, or NULL.
 */
function _provision_drupal_package_origin($package) {
  if (is_array($package)) {
    return (isset($package['origin']) && is_numeric($package['origin'])) ? (int) $package['origin'] : NULL;
  }
  return (is_object($package) && isset($package->origin) && is_numeric($package->origin)) ? (int) $package->origin : NULL;
}

/**
 * Merge package lists, the later list winning a name found in more than one.
 *
 * When every copy carries the origin a package scan tags it with, a name
 * keeps the copy of the highest origin, the one the core runs, so a
 * profile's copy of a module no longer beats the root directory's on Drupal
 * 8 and later or Backdrop, nor sites/all's on Drupal 6 and 7. Lists without
 * the tag (packages a Verify before the tag recorded) merge as before.
 */
function _provision_drupal_merge_packages($lists) {
  $tagged = TRUE;
  foreach ($lists as $list) {
    foreach ($list as $package) {
      if (_provision_drupal_package_origin($package) === NULL) {
        $tagged = FALSE;
      }
    }
  }
  $merged = array();
  foreach ($lists as $list) {
    if (!$tagged) {
      $merged = array_merge($merged, $list);
      continue;
    }
    foreach ($list as $name => $package) {
      if (isset($merged[$name]) && _provision_drupal_package_origin($merged[$name]) > _provision_drupal_package_origin($package)) {
        continue;
      }
      $merged[$name] = $package;
    }
  }
  return $merged;
}

/**
 * Refuse a deploy onto a platform whose copy of a site's module is older.
 *
 * Each module the site has enabled is compared with the platform's copy the
 * site will run. Of the base list's copy and the install profile's, that is
 * the one whose origin ranks higher. On Drupal 6 and 7 sites/all's list goes
 * after the profile's, as those cores search it after the profile, which also
 * decides it for packages a Verify recorded before copies carried an origin.
 * A module in the site's own folder moves with the site, so its own copy is
 * the one that runs and no platform copy is compared. The deploys of Drupal
 * and of Backdrop both call it.
 *
 * The site's packages are those its context holds when the deploy has
 * written the site's drushrc.php and loaded it. A Clone, a Migrate and a
 * Restore of the panel run the deploy in a child that loads no site context
 * before that write, so the file holds none and nothing is compared; for
 * those tasks the panel's own comparison of the two platforms is the check.
 *
 * @param array $site_packages
 *   The site's packages, its enabled modules with their schema numbers.
 * @param array $drupal_packages
 *   The target platform's packages, as its Verify recorded them.
 * @param bool $sites_all_last
 *   TRUE on Drupal 6 and 7, whose sites/all wins over the install profile.
 */
function _provision_drupal_deploy_schema_check($site_packages, $drupal_packages, $sites_all_last) {
  $lists = array(isset($drupal_packages['base']['modules']) ? $drupal_packages['base']['modules'] : array());
  if (isset($site_packages['profiles'])) {
    $profiles = array_keys($site_packages['profiles']);
    $profile = $profiles[0];
    if (isset($drupal_packages['profiles'][$profile]['modules'])) {
      $lists[] = $drupal_packages['profiles'][$profile]['modules'];
    }
  }
  if ($sites_all_last && isset($drupal_packages['sites-all']['modules'])) {
    $lists[] = $drupal_packages['sites-all']['modules'];
  }
  // The copy Drupal runs of a module more than one list holds.
  $merged_modules = (count($lists) > 1) ? _provision_drupal_merge_packages($lists) : $lists[0];

  if (isset($site_packages['modules']) && is_array($site_packages['modules'])) {
    foreach ($site_packages['modules'] as $name => $module) {
      if ($module['status'] == 1) {
        if (isset($module['platform']) && $module['platform'] == -1) {
          drush_log(dt("The !name module is installed in the site's modules directory. Skipping schema version check.", array('!name' => $name)), 'info');
        }
        elseif (!array_key_exists($name, $merged_modules)) {
          drush_log(dt("Could not find a version of the !name module", array('!name' => $name)), 'warning');
        }
        else {
          if (($merged_modules[$name]['schema_version'] > 0) && ($module['schema_version'] > $merged_modules[$name]['schema_version'])) {
            drush_set_error('PROVISION_SCHEMA_UPGRADE_FAILURE',
              dt("The version of the !name module found on this platform (!versionB) has a lower Schema version than the one the site has installed (!versionA)",
              array('!name' => $name, '!versionA' => $module['schema_version'], '!versionB' => $merged_modules[$name]['schema_version'])));
          }
          else {
            drush_log(dt("Found a valid version of the !name module with schema version !schema_version",
              array('!name' => $name, '!schema_version' => $merged_modules[$name]['schema_version'])));
          }
        }
      }
    }
  }
}

/**
 * Find the .info.yml file of each Drupal 8+ extension of one type in a scope.
 *
 * Drupal goes by the type an .info.yml declares, wherever the file sits: a
 * theme a module ships in its own folder (Canvas's canvas_stark) is a theme,
 * and a module inside a theme's folder is a module. So each scope's modules
 * and themes folders are both searched, the folder of the type's own kind
 * last so it wins a name found in both, and the scopes in their order (core,
 * sites/all, the root directory; a profile's own), the later winning a name
 * found twice, as in Drupal's discovery. A file that declares no type is no
 * extension, and tests folders are left out, as Drupal's discovery leaves
 * them out unless a site turns test discovery on (BOA never does): a test
 * module or theme is on no site, and one named like a real extension took
 * the real one's place.
 *
 * @param string $type
 *   'module' or 'theme'.
 *
 * @return array
 *   drush_scan_directory() file objects keyed by machine name.
 */
function _provision_drupal_find_info_files($scope, $key, $type) {
  $own = ($type == 'theme') ? 'themes' : 'modules';
  $other = ($type == 'theme') ? 'modules' : 'themes';
  // Both lists come from one scope, so they pair up by position.
  $own_paths = array_values(_provision_drupal_search_paths($scope, $key, $own));
  $other_paths = array_values(_provision_drupal_search_paths($scope, $key, $other));
  $skip = array('.', '..', 'CVS', '.svn', 'tests');
  $files = array();
  foreach ($own_paths as $i => $path) {
    $folders = array();
    if (isset($other_paths[$i])) {
      $folders[] = $other_paths[$i];
    }
    $folders[] = $path;
    foreach ($folders as $folder) {
      foreach (drush_scan_directory($folder, "/\.info\.yml$/", $skip, 0, TRUE, 'name') as $name => $file) {
        // The name less its '.info' (drush keys 'x.info.yml' as 'x.info'); as
        // in Drupal's discovery, only a valid PHP function name is an extension.
        $machine = basename($name, '.info');
        if (!preg_match('/^[a-zA-Z_\x80-\xff][a-zA-Z0-9_\x80-\xff]*$/', $machine)) {
          continue;
        }
        if (_provision_drupal_info_type($file->filename) === $type) {
          $file->origin = _provision_drupal_origin($scope, $key, $file->filename);
          $files[$machine] = $file;
        }
      }
    }
  }
  return $files;
}

/**
 * The source a module's update hooks are read from.
 *
 * Drupal knows a module's update hooks once it has run the module's .install
 * file, so a file that one includes holds hooks of the module too, and so does
 * a file the included one includes in turn (Varbase keeps its hooks two levels
 * down). Each file is read once; the includes of a file out of the module's own
 * folder are not followed. An include names its file by a quoted path, taken
 * from the folder of the file it stands in, then from the module's. Some
 * modules (webform) load a hooks file by its name alone.
 *
 * @param string $dir
 *   The module's folder.
 * @param string $name
 *   The module's machine name.
 *
 * @return string
 *   The .install file's source, then each included file's.
 */
function _provision_drupal_install_source($dir, $name) {
  $own = realpath($dir);
  if ($own === FALSE) {
    return '';
  }
  $source = '';
  $seen = array();
  $level = array(sprintf('%s/%s.install', $dir, $name), sprintf('%s/includes/%s.install.update.inc', $dir, $name));
  for ($depth = 0; $level && $depth <= 10; $depth++) {
    $next = array();
    foreach ($level as $file) {
      $path = realpath($file);
      if ($path === FALSE || isset($seen[$path]) || !is_file($path) || !is_readable($path)) {
        continue;
      }
      $seen[$path] = TRUE;
      $text = str_replace("\r", "\n", str_replace("\r\n", "\n", file_get_contents($path)));
      $source .= "\n" . $text;
      if ($depth > 0 && strpos($path, $own . '/') !== 0) {
        continue;
      }
      $matches = array();
      preg_match_all('!^\s*(include|require)(_once)?[\s\.\w\(]+([\'\"]{1}([\\\s\w\-\.\/]*)[\'\"]{1})!m', $text, $matches);
      foreach ($matches[4] as $include) {
        $include = ltrim($include, '/');
        $here = dirname($path) . '/' . $include;
        $next[] = is_file($here) ? $here : $own . '/' . $include;
      }
    }
    $level = $next;
  }
  return $source;
}

/**
 * Find modules in a certain scope.
 *
 * This function is general enough that it works for all supported
 * versions of Drupal.
 */
function _provision_drupal_find_modules($scope, $key = '') {
  $files = array();

  if (drush_drupal_major_version() >= 8) {
    $files = _provision_drupal_find_info_files($scope, $key, 'module');
  }
  else {
    $files = _provision_drupal_scan_paths($scope, $key, 'modules');
  }

  foreach ($files as $name => $info) {
    if (drush_drupal_major_version() >= 8) {
      $yaml_file = sprintf("%s/%s.info.yml", dirname($info->filename), $name);
      if(!file_exists($yaml_file)) {
        drush_log(dt("@name.info.yml not found.", array("@name" => $name)), 'notice');
        unset($files[$name]);
        continue;
      }
      $files[$name]->info = Symfony\Component\Yaml\Yaml::parse(file_get_contents($yaml_file));
      if (!empty($files[$name]->info['name'])) {
        $files[$name]->name = $files[$name]->info['name'];
      }
    }
    else {
      $info_file = sprintf("%s/%s.info", dirname($info->filename), $name);
      $files[$name]->info = provision_parse_info_file($info_file);
    }
    // Skip hidden modules
    if (isset($files[$name]->info['hidden']) && $files[$name]->info['hidden'] != FALSE) {
      unset($files[$name]);
      continue;
    }
    $install_file = sprintf("%s/%s.install", dirname($info->filename), $name);
    // A module whose code shows no update hook records no schema number (0),
    // which the panel's comparison, its Compare page and the deploy check all
    // read as unknown, as on Drupal 7. Drupal installs such a module at
    // \Drupal::CORE_MINIMUM_SCHEMA_VERSION, 8000 on every release from 8 on
    // (https://www.drupal.org/node/2186315), but a site upgraded from a release
    // that had hooks keeps their last number when the hooks are gone: a floor
    // here turned that site into a false downgrade, and the floor of
    // major * 1000 counted every such module as an upgrade between identical
    // platforms from Drupal 9 on.
    $schema_version = 0;
    if (file_exists($install_file)) {
      $source = _provision_drupal_install_source(dirname($info->filename), $name);
      // Only a function named after the module is its update hook.
      $function_matches = array();
      preg_match_all('!function\s*&?' . preg_quote($name, '!') . '_update_([0-9]+)\s*\(.*?\s*\{!i', $source, $function_matches);

      if (count($function_matches[0])) {
        $schema_version = max($schema_version, max($function_matches[1]));
      }
      // A module that dropped its old update hooks keeps their last number in
      // hook_update_last_removed(); core counts it as the module's schema on
      // install and update, so a site already at that schema is no downgrade.
      // A comment may stand before its return, read on Drupal 8 and later alone:
      // Backdrop's system module answers a Drupal 7 number that way, and no
      // Backdrop site records it.
      $gap = (drush_drupal_major_version() >= 8) ? '(?:\s++|//[^\n]*\n|#[^\n]*\n|/\*[\s\S]*?\*/)*+' : '\s*';
      $removed_matches = array();
      if (preg_match('!function\s*&?' . preg_quote($name, '!') . '_update_last_removed\s*\(\s*\)[^{]*\{' . $gap . 'return\s+([0-9]+)\s*;!', $source, $removed_matches)) {
        $schema_version = max($schema_version, (int) $removed_matches[1]);
      }
    }
    // Drupal 8 and later never install a module below 8000, whatever lower
    // update hooks or hook_update_last_removed() number its code still carries
    // from Drupal 7: a site records 8000 for it, so the lower number here read
    // as a downgrade from the site's own platform.
    if ($schema_version > 0 && $schema_version < 8000 && drush_drupal_major_version() >= 8) {
      $schema_version = 8000;
    }
    $files[$name]->schema_version = $schema_version;

    // If version is missing, or if version is set to 'VERSION', use "drush_drupal_version()".
    // The VERSION constant used in Git checkouts. Also appears when using DEV modules in composer.
    // A Drupal 8+ module that ships no version key at all takes the release
    // Composer installed; 'VERSION' stays core's, as the site scan reads it.
    if (empty($files[$name]->info['version']) || $files[$name]->info['version'] == 'VERSION') {
      $composer_version = (empty($files[$name]->info['version']) && drush_drupal_major_version() >= 8)
        ? _provision_composer_installed_version(dirname($info->filename)) : FALSE;
      $files[$name]->version = $composer_version ? $composer_version : drush_drupal_version();
    }
    else {
      $files[$name]->version = $files[$name]->info['version'];
    }
  }
  return $files;
}

/**
 * The release Composer installed the package holding $dir from, or FALSE.
 *
 * A Drupal 8+ module installed from a Git or Packagist source (CiviCRM's
 * Drupal module, for one) ships no version key: the platform scan recorded
 * Drupal's own release for it and the site scan none, so the panel showed the
 * wrong one or "Unknown" and the Migrate form compared those. Composer's
 * vendor/composer/installed.json, beside the docroot or one level above it,
 * names the package's release by its install path. Core, a dev branch, a
 * package Composer 1 recorded without an install path, a directory no package
 * holds and an installed.json the user cannot read all keep the old reading.
 */
function _provision_composer_installed_version($dir) {
  static $maps = array();
  $root = drush_get_context('DRUSH_SELECTED_DRUPAL_ROOT');
  $real_dir = realpath($dir);
  if (empty($root) || $real_dir === FALSE) {
    return FALSE;
  }
  $json = FALSE;
  foreach (array($root, dirname($root)) as $base) {
    if (is_file($base . '/vendor/composer/installed.json') && is_readable($base . '/vendor/composer/installed.json')) {
      $json = $base . '/vendor/composer/installed.json';
      break;
    }
  }
  if ($json === FALSE) {
    return FALSE;
  }
  if (!isset($maps[$json])) {
    $maps[$json] = array();
    $data = json_decode(file_get_contents($json), TRUE);
    $packages = (is_array($data) && isset($data['packages'])) ? $data['packages'] : $data;
    if (is_array($packages)) {
      foreach ($packages as $package) {
        if (!is_array($package) || empty($package['install-path']) || empty($package['version'])
          || !isset($package['name']) || $package['name'] === 'drupal/core') {
          continue;
        }
        $version = preg_replace('/^v(?=[0-9])/', '', $package['version']);
        if (!preg_match('/^[0-9]+(\.[0-9]+)*([-.+][0-9A-Za-z.]+)?$/', $version)
          || preg_match('/(^dev-|-dev$)/', $version)) {
          continue;
        }
        $path = realpath(dirname($json) . '/' . $package['install-path']);
        if ($path !== FALSE) {
          $maps[$json][$path] = $version;
        }
      }
    }
  }
  $found = FALSE;
  $length = 0;
  foreach ($maps[$json] as $path => $version) {
    if (($real_dir === $path || strpos($real_dir, $path . '/') === 0) && strlen($path) > $length) {
      $found = $version;
      $length = strlen($path);
    }
  }
  return $found;
}

function provision_parse_info_file($filename) {
  $info = array();

  $defaults = array(
    'dependencies' => array(),
    'description' => '',
    'version' => NULL,
    'php' => DRUPAL_MINIMUM_PHP,
  );

  if (file_exists($filename)) {
    $info = _provision_drupal_parse_info_file($filename);
  }

  // Merge in defaults and return
  return $info + $defaults;
}

/**
 * Set up the $_SERVER environment variable so that drupal can correctly parse the settings.php file.
 * The real credentials are stored in the Apache vhost of the relevant site, to prevent leaking of
 * sensitive data to site administrators with PHP access who might otherwise access such credentials
 * potentially of other sites' settings.php in a multisite set-up.
 *
 * Fire hook_provision_prepare_environment() so other scripts can react to this
 * step and add more information or take other actions.
 */
function provision_prepare_environment() {
  $fields = array('db_type', 'db_host', 'db_user', 'db_passwd', 'db_name', 'db_port');
  foreach ($fields as $key) {
    $_SERVER[$key] = drush_get_option($key, NULL, 'site');
  }

  // As of Drupal 7 there is no more mysqli type
  if (drush_drupal_major_version() >= 7) {
    $_SERVER['db_type'] = ($_SERVER['db_type'] == 'mysqli') ? 'mysql' : $_SERVER['db_type'];
  }

  // Invoke provision_prepare_environment: Allow other scripts to react to the
  // preparation of the environment variables.
  drush_command_invoke_all('provision_prepare_environment');

}

/**
 * Export the site DB credentials into the real process environment.
 *
 * provision_prepare_environment() assigns $_SERVER in THIS process only, which
 * a spawned site-local Drush never inherits. With cloaked credentials that child
 * bootstraps a settings.php whose $databases is defined only when
 * $_SERVER['db_name'] is set, so without this it cannot connect. putenv() puts
 * the values in the environment the child is forked with; the CLI SAPI exposes
 * them through $_SERVER there regardless of variables_order.
 *
 * Call immediately before any drush_shell_cd_and_exec() of a site-local Drush.
 */
function provision_prepare_environment_subprocess() {
  $fields = array('db_type', 'db_host', 'db_user', 'db_passwd', 'db_name', 'db_port');
  foreach ($fields as $key) {
    $value = drush_get_option($key, NULL, 'site');
    if ($value === NULL) {
      continue;
    }
    if ($key == 'db_type' && $value == 'mysqli') {
      $value = 'mysql';
    }
    putenv($key . '=' . $value);
  }
}

/**
 * Drop the site DB credentials from the process environment.
 *
 * The exported values outlive the subprocess that needed them. A later site in
 * the same run would otherwise inherit them, and because the cloaked
 * settings.php only consults its own credentials when $_SERVER['db_name'] is
 * absent, a stale value silently wins -- connecting the wrong database. Always
 * pair with provision_prepare_environment_subprocess().
 */
function provision_clear_environment_subprocess() {
  $fields = array('db_type', 'db_host', 'db_user', 'db_passwd', 'db_name', 'db_port');
  foreach ($fields as $key) {
    putenv($key);
  }
}


/**
 * Reload drushrc files (if available) from several possible locations.
 *
 * Because the base drush_load_config method only uses an include_once,
 * we run into issues when provision commands call other commands that
 * modify these config files.
 *
 * For the changes to become available, and more importantly passed to the
 * front end, we need to call this function after calling provision commands.
 */
function provision_reload_config($context, $file = NULL) {
  $file = ($file) ? $file : _drush_config_file($context);
  if (file_exists($file)) {
    drush_log("Reloading $context drushrc.php from $file");
    include($file);
    // $options will be defined by the config file included above.
    if (count($options)) {
      $options = array_merge(drush_get_context($context, array()), $options);
      drush_set_context($context, $options);
    }
  }
}

/**
 * Maintain a symlink to the site within a client directory
 *
 * This creates a directory structure like this:
 *
 * ~/clients/foo/example.org -> ~/platforms/.../sites/example.org
 * ~/clients/bar/bar.example.com -> ~/platforms/.../sites/bar.example.com
 *
 * @todo this probably doesn't belong in this file
 */
function _provision_client_create_symlink() {
  if (d()->client_name) {
    $sites_dir = d()->server->clients_path . '/' . d()->client_name;
    provision_file()->create_dir($sites_dir, dt('Client home directory for @client', array('@client' => d()->client_name)), 0750);
    _provision_client_delete_old_symlink();
    provision_file()->symlink(d()->site_path, $sites_dir . '/' . d()->uri)
      ->succeed('Created symlink @path to @target')
      ->fail('Could not create symlink @path to @target: @reason');
  }
}

/**
 * Delete dangling symlinks for this site.
 *
 * This is a crude implementation, as we do not have the old client name so we
 * need to iterate over the directories. We only remove the first entry we
 * find to save some I/O.
 */
function _provision_client_delete_old_symlink() {
  $previous = d()->server->clients_path . '/' . d()->client_name . '/' . d()->uri;
  // this is necessary because unlink doesn't fail on missing files (!)
  $found = (is_file($previous) || is_link($previous));
  provision_file()->unlink($previous);
  if (!$found) {
    drush_log(dt("couldn't find previous client symlink, iterating through all sites"));
    // only iterate if the symlink location changed
    if ($dh = @opendir(d()->server->clients_path)) {
      while (($file = readdir($dh)) !== false) {
        if ($file != '.' && $file != '..') {
          $path = d()->server->clients_path . '/' . $file . '/' . d()->uri;
          if (is_file($path) || is_link($path)) {
            provision_file()->unlink($path);
            drush_log(dt("removed previous symlink in @path", array("@path" => $path)), 'success');
            break; // found it
          }
        }
      }
      closedir($dh);
    }
  }
}

/**
 * Delete the site symlink within the client directory
 *
 * This deletes the site symlink created on verify/install
 *
 * @see _provision_client_create_symlink()
 */
function _provision_client_delete_symlink() {
  if (d()->client_name) {
    $link = d()->server->clients_path . '/' . d()->client_name . '/' . d()->uri;
    // provision_file()->unlink() reports success for a path it did not
    // remove (missing, or a directory), so the log said "Deleted symlink" on
    // every Grav and Textpattern Verify: act, and say so, only when there is
    // a link or a file to remove.
    if (!is_link($link) && !is_file($link)) {
      return;
    }
    provision_file()->unlink($link)
      ->succeed('Deleted symlink @path')
      ->fail('Failed to delete symlink @path: @reason');
  }
}

/**
 * Find available languages for a profile.
 */
function _provision_find_profile_languages($profile_path) {
  $languages = array();

  // English is default.
  $languages['en'] = 1;

  // Find languages available.
  $files = array_keys(drush_scan_directory($profile_path . '/translations', '/\.po$/', array('.', '..', 'CVS'), 0, FALSE, 'filepath'));
  $files = array_merge($files, array_keys(drush_scan_directory($profile_path, '/\.po$/', array('.', '..', 'CVS'), 0, FALSE, 'filepath')));
  if (is_array($files)) {
    foreach ($files as $file) {
      if (preg_match('!(/|\.)([^\./]+)\.po$!', $file, $langcode)) {
        $languages[$langcode[2]] = 1; // use the language name as an index to weed out duplicates
      }
    }
  }
  return array_keys($languages);
}

/**
 * Resolve the box-level Valkey wiring the hosted sites cache through.
 *
 * The rendered settings chain partial (global-valkey.inc) carries the
 * connection literals every site's settings.php consumes, and the live
 * password additionally sits in a pass file the same chain prefers. Both are
 * world-readable by design (the web runtime reads them as the site user), so
 * the account user running Provision tasks can read them too; where each
 * account has a Valkey login of its own, the pass file is root's and the
 * account's own login and database are used instead. Parse the
 * rendered literals instead of re-deriving any value: these files are the
 * system of record for what the sites actually connect to. Returns FALSE when
 * the box has no such wiring (e.g. vanilla Aegir), which callers treat as
 * nothing-to-purge.
 */
function _provision_valkey_conf() {
  $conf_file = '/data/conf/global/global-valkey.inc';
  if (!is_readable($conf_file)) {
    return FALSE;
  }
  $data = file_get_contents($conf_file);
  if (!is_string($data) || $data === '') {
    return FALSE;
  }
  $host = '';
  $port = 0;
  $pass = '';
  if (preg_match("/\\\$settings\\['redis\\.connection'\\]\\['host'\\]\\s*=\\s*'([^']+)'/", $data, $m)) {
    $host = $m[1];
  }
  if (preg_match("/\\\$settings\\['redis\\.connection'\\]\\['port'\\]\\s*=\\s*'?(\\d+)'?/", $data, $m)) {
    $port = (int) $m[1];
  }
  if (preg_match("/\\\$settings\\['redis\\.connection'\\]\\['password'\\]\\s*=\\s*'([^']*)'/", $data, $m)) {
    $pass = $m[1];
  }
  if ($host === '') {
    return FALSE;
  }
  // The pass file overrides the rendered literal, mirroring the runtime chain
  // (global-if-valkey.inc reads the same file before probing the server).
  $pass_file = '/data/conf/valkey/pass.inc';
  if (is_readable($pass_file)) {
    $pass_live = trim((string) @file_get_contents($pass_file));
    if ($pass_live !== '') {
      $pass = $pass_live;
    }
  }
  $conf = array('host' => $host, 'port' => $port, 'pass' => $pass, 'user' => '', 'db' => NULL);
  // Where each account has a Valkey login and a database of its own, its
  // sites cache there and nowhere else, and the task's user (the account's,
  // or aegir for the master) reaches no other: the login is the one its own
  // group reads, as the sites' command line takes it (global-if-valkey.inc).
  if (is_file('/data/conf/valkey/acct/armed') && function_exists('posix_geteuid')
      && posix_geteuid() !== 0) {
    $conf['user'] = FALSE;
    $grp = function_exists('posix_getgrgid') ? @posix_getgrgid(posix_getegid()) : FALSE;
    if (is_array($grp) && isset($grp['name']) && preg_match('/^[a-z0-9][a-z0-9._-]{0,63}$/', $grp['name'])) {
      $login_file = '/data/conf/valkey/acct/' . $grp['name'] . '.inc';
      $st = @lstat($login_file);
      if (is_array($st) && ($st['mode'] & 0170000) === 0100000 && $st['uid'] === 0 && is_readable($login_file)) {
        $f = preg_split('/\s+/', trim((string) @file_get_contents($login_file, FALSE, NULL, 0, 256)));
        if (count($f) === 3 && preg_match('/^[a-z0-9][a-z0-9._-]{0,63}$/', $f[0])
            && preg_match('/^[1-9][0-9]{0,4}$/', $f[1]) && preg_match('/^[A-Za-z0-9]{16,128}$/', $f[2])) {
          $conf['user'] = $f[0];
          $conf['db'] = (int) $f[1];
          $conf['pass'] = $f[2];
        }
      }
    }
  }
  return $conf;
}

/**
 * Read one RESP reply from an open Valkey/Redis stream.
 *
 * Returns array('type' => status|error|int|bulk|array, 'value' => mixed),
 * or FALSE on a broken/timed-out stream. Array replies nest the same shape.
 */
function _provision_valkey_read_reply($fp) {
  $line = fgets($fp);
  if ($line === FALSE) {
    return FALSE;
  }
  $type = substr($line, 0, 1);
  $payload = rtrim(substr($line, 1), "\r\n");
  if ($type === '+') {
    return array('type' => 'status', 'value' => $payload);
  }
  if ($type === '-') {
    return array('type' => 'error', 'value' => $payload);
  }
  if ($type === ':') {
    return array('type' => 'int', 'value' => (int) $payload);
  }
  if ($type === '$') {
    $blen = (int) $payload;
    if ($blen < 0) {
      return array('type' => 'bulk', 'value' => NULL);
    }
    $data = '';
    $need = $blen + 2;
    while (strlen($data) < $need) {
      $chunk = fread($fp, $need - strlen($data));
      if ($chunk === FALSE || $chunk === '') {
        return FALSE;
      }
      $data .= $chunk;
    }
    return array('type' => 'bulk', 'value' => substr($data, 0, $blen));
  }
  if ($type === '*') {
    $count = (int) $payload;
    if ($count < 0) {
      return array('type' => 'array', 'value' => NULL);
    }
    $items = array();
    for ($i = 0; $i < $count; $i++) {
      $item = _provision_valkey_read_reply($fp);
      if ($item === FALSE) {
        return FALSE;
      }
      $items[] = $item;
    }
    return array('type' => 'array', 'value' => $items);
  }
  return FALSE;
}

/**
 * Send one command to Valkey/Redis over an open stream and read the reply.
 *
 * Speaks raw RESP so the purge works from the Aegir Drush 8 CLI on any PHP
 * the box pins (no phpredis dependency, PHP 5.6 floor) and the password never
 * appears on a command line. Returns the _provision_valkey_read_reply() shape
 * or FALSE on a broken stream.
 */
function _provision_valkey_cmd($fp, $args) {
  $out = '*' . count($args) . "\r\n";
  foreach ($args as $arg) {
    $arg = (string) $arg;
    $out .= '$' . strlen($arg) . "\r\n" . $arg . "\r\n";
  }
  $len = strlen($out);
  $sent = 0;
  while ($sent < $len) {
    $n = fwrite($fp, substr($out, $sent));
    if ($n === FALSE || $n === 0) {
      return FALSE;
    }
    $sent += $n;
  }
  return _provision_valkey_read_reply($fp);
}

/**
 * Delete every key matching one prefix in the currently SELECTed database.
 *
 * Purge-to-empty: one SCAN pass can miss keys written mid-iteration by
 * still-in-flight workers of a dying site -- observed live, where a single
 * pass left survivors and the freshly installed same-name site then rebuilt
 * its router table from the stale cached container. Re-sweeps until a full
 * pass finds nothing, bounded so a persistent concurrent writer cannot make
 * the task spin forever. UNLINK keeps the deletion off the server's main
 * thread; ancient pre-4.0 Redis without it falls back to DEL for the rest of
 * the run (via $use_del, shared across calls by reference). Keys starting
 * with $keep, the namespace of a site copy that is still serving, are left
 * alone and do not count as found, so that copy writing on does not keep the
 * sweep going.
 *
 * Returns the number of keys deleted, or FALSE on a protocol/stream failure.
 */
function _provision_valkey_purge_prefix($fp, $prefix, &$use_del, $keep = '') {
  $deleted = 0;
  for ($sweep = 0; $sweep < 8; $sweep++) {
    $found = 0;
    $cursor = '0';
    do {
      $reply = _provision_valkey_cmd($fp, array('SCAN', $cursor, 'MATCH', $prefix . '*', 'COUNT', '500'));
      if ($reply === FALSE || $reply['type'] !== 'array' || !is_array($reply['value']) || count($reply['value']) < 2) {
        return FALSE;
      }
      $cursor = (string) $reply['value'][0]['value'];
      $keys = array();
      if (is_array($reply['value'][1]['value'])) {
        foreach ($reply['value'][1]['value'] as $key_reply) {
          if (isset($key_reply['value']) && is_string($key_reply['value'])
            && ($keep === '' || strpos($key_reply['value'], $keep) !== 0)) {
            $keys[] = $key_reply['value'];
          }
        }
      }
      if (count($keys)) {
        $found += count($keys);
        $verb = $use_del ? 'DEL' : 'UNLINK';
        $dreply = _provision_valkey_cmd($fp, array_merge(array($verb), $keys));
        if ($dreply !== FALSE && $dreply['type'] === 'error' && !$use_del) {
          $use_del = TRUE;
          $dreply = _provision_valkey_cmd($fp, array_merge(array('DEL'), $keys));
        }
        if ($dreply === FALSE) {
          return FALSE;
        }
        if ($dreply['type'] === 'int') {
          $deleted += $dreply['value'];
        }
      }
    } while ($cursor !== '0');
    if ($found === 0) {
      break;
    }
    if ($sweep == 7) {
      drush_log(dt('VALKEY/PURGE sweep bound reached for prefix !prefix -- something kept writing; keys removed so far: !n', array('!prefix' => $prefix, '!n' => $deleted)), 'warning');
    }
  }
  return $deleted;
}

/**
 * Purge every cache namespace belonging to one site from the shared store.
 *
 * The hosted sites share one Valkey/Redis instance; each site's keys are
 * scoped only by prefix: md5(<host>)_sn_* (D8+ integration, compiled
 * container and routing included), md5(<host>)_n_* (D7 integration) and
 * <host>_z_* (front-end page cache, also consumed as cache_prefix when the
 * front-end block is active). All three use the www-stripped site name. A
 * subdirectory site's is its own name, the uri of its context and not its
 * address (example.com/blog), on the web and on the command line alike, so
 * its purge reaches its own entries only; a uri carrying a path is cut to
 * its host part. The md5 scoping makes matching
 * another site's keys impossible; the plain-host _z_ pattern cannot match a
 * different host either (the match is anchored at the key start).
 *
 * Databases are enumerated from INFO keyspace (falling back to 0..15) rather
 * than trusting the single rendered base literal: the poison was observed in
 * the configured base, but containers have also been observed in db0, and a
 * box whose base changed over time leaves keys behind in the old base. The
 * prefixes are site-unique, so sweeping every populated database stays
 * strictly site-scoped.
 *
 * On Drupal 10, 11 and 12 the cache module adds a segment of each copy's own
 * after md5(<host>)_sn_ (see _provision_valkey_site_copy_prefix()), so the
 * md5(<host>)_sn_ prefix still reaches every copy of the site. $keep names
 * the one namespace to spare: the live site's, while a Migrate builds its
 * copy under the same name.
 *
 * Non-fatal by design: logs and returns FALSE on any failure -- a cache
 * purge must never fail a delete or install task. Boxes without the wiring
 * (vanilla Aegir) skip silently.
 */
function _provision_valkey_purge_site($uri, $keep = '') {
  $host = _provision_valkey_site_host($uri);
  if ($host === '') {
    return FALSE;
  }
  // The plain-host <host>_z_ prefix goes into a SCAN MATCH glob verbatim, so
  // a host carrying glob metacharacters (*, ?, [) could match other sites'
  // keys. Site URIs are hostnames, so gate on the DNS-safe charset and skip
  // anything else (the md5 prefixes would be safe, but a URI this malformed
  // has no namespace of its own to purge anyway).
  if (!preg_match('/^[a-z0-9._-]+$/', $host)) {
    drush_log(dt('VALKEY/PURGE host part of !uri is not a plain hostname; skipping purge', array('!uri' => $uri)), 'warning');
    return FALSE;
  }
  $prefixes = array(
    md5($host) . '_sn_',
    md5($host) . '_n_',
    $host . '_z_'
  );
  return _provision_valkey_purge_prefixes($prefixes, $uri, $keep);
}

/**
 * The name a site's cache namespaces are keyed by: the host part of its uri,
 * lowercased, without a leading www. ('' when there is none).
 */
function _provision_valkey_site_host($uri) {
  $host = strtolower(trim((string) $uri));
  $slash = strpos($host, '/');
  if ($slash !== FALSE) {
    $host = substr($host, 0, $slash);
  }
  // Strip the leading www. exactly like the runtime prefix builders do.
  $host = preg_replace('`^www\.`', '', $host);
  return is_string($host) ? $host : '';
}

/**
 * The cache namespace one copy of a Drupal 10, 11 or 12 site writes to.
 *
 * The cache modules BOA ships for Drupal 10, 11 and 12 key each copy of a site by
 * its database as well as its name: md5(<name>)_sn_, then the first eight hex
 * digits of md5("<db host>/<db name>/<table prefix>") and an underscore
 * (RedisPrefixTrait::getSiteCopySegment()). BOA's settings set no table
 * prefix, and the db_host here is the value the site's settings.php reads on
 * the web and on the command line alike. A namespace this does not name (a
 * table prefix added in local settings, an older module, Drupal 8 or 9) is
 * simply not spared or not removed. Returns '' when the name or the database
 * is unknown.
 */
function _provision_valkey_site_copy_prefix($uri, $db_host, $db_name) {
  $host = _provision_valkey_site_host($uri);
  $db_host = strtolower(trim((string) $db_host));
  $db_name = (string) $db_name;
  if ($host === '' || $db_host === '' || $db_name === '') {
    return '';
  }
  return md5($host) . '_sn_' . substr(md5($db_host . '/' . $db_name . '/'), 0, 8) . '_';
}

/**
 * The live site's namespace a deploy was told to spare, when it is one.
 *
 * A same-name Migrate passes its source's namespace as the valkey_keep_prefix
 * option of the deploy; anything not shaped like a namespace of this site's
 * name is ignored, so the purge then sweeps everything as before. Never the
 * copy's own namespace either: the database service creates the copy's
 * database before this purge runs, and a copy whose namespace matched the
 * live site's would read that site's entries, written by another core.
 */
function _provision_valkey_keep_prefix($uri) {
  $keep = _provision_valkey_copy_namespace((string) drush_get_option('valkey_keep_prefix', ''), $uri);
  if ($keep === '' || $keep === _provision_valkey_site_copy_prefix($uri, drush_get_option('db_host', '', 'site'), drush_get_option('db_name', '', 'site'))) {
    return '';
  }
  return $keep;
}

/**
 * $ns when it is one copy's namespace of this site's name, else ''.
 *
 * Checked wherever a namespace arrives through an option, so nothing but
 * md5(<name>)_sn_<8 hex>_ of this very name is ever spared or purged by it.
 */
function _provision_valkey_copy_namespace($ns, $uri) {
  $host = _provision_valkey_site_host($uri);
  if ($ns === '' || $host === '' || !preg_match('/^[0-9a-f]{32}_sn_[0-9a-f]{8}_\z/', $ns)
    || strpos($ns, md5($host) . '_sn_') !== 0) {
    return '';
  }
  return $ns;
}

/**
 * Purge every cache namespace belonging to one Backdrop site.
 *
 * The Backdrop redis integration namespaces keys by the site's DB
 * coordinates, not its host: md5(db_host . db_name . db_table_prefix)
 * (redis_backdrop Redis_Client::getGlobalPrefix(), mirroring what core does
 * with database caching). The rendered Backdrop settings always write an
 * empty table prefix, and the runtime host string is the same db_host value
 * Provision holds (the settings template serves it from the creds this task
 * wrote), so the md5 rebuilt here byte-matches the runtime one. Aegir derives
 * the db name deterministically from the URI, so a site recreated (or cloned
 * into) the same name lands in the same namespace and inherits the deleted
 * predecessor's keys -- the same poisoning the Drupal purge closes.
 *
 * An md5 is 32 fixed hex chars, so the bare-prefix match cannot touch another
 * site's namespace, and no charset gate is needed (nothing user-shaped enters
 * the pattern). Missing db options (nothing provisioned yet) skip silently:
 * with no db there is no namespace to purge.
 */
function _provision_valkey_purge_backdrop_site($uri) {
  $db_host = (string) drush_get_option('db_host', '');
  $db_name = (string) drush_get_option('db_name', '');
  if ($db_host === '' || $db_name === '') {
    drush_log(dt('VALKEY/PURGE no db credentials in context for !uri; nothing to purge', array('!uri' => $uri)), 'info');
    return TRUE;
  }
  return _provision_valkey_purge_prefixes(array(md5($db_host . $db_name)), $uri);
}

/**
 * Purge every key under the given prefixes from the shared store.
 *
 * The connection/sweep core shared by the Drupal (host-keyed) and Backdrop
 * (db-keyed) namespace purges; see _provision_valkey_purge_site() for the
 * full rationale. The caller is responsible for prefixes that cannot match
 * another site's keys and are safe as SCAN MATCH globs. Keys starting with
 * $keep are spared (see _provision_valkey_purge_prefix()).
 */
function _provision_valkey_purge_prefixes($prefixes, $uri, $keep = '') {
  $conf = _provision_valkey_conf();
  if ($conf === FALSE) {
    drush_log(dt('VALKEY/PURGE no cache store wiring on this box; nothing to purge for !uri', array('!uri' => $uri)), 'info');
    return TRUE;
  }
  if ($keep !== '') {
    drush_log(dt('VALKEY/PURGE keeps the live site\'s cache namespace !keep for !uri', array('!keep' => $keep, '!uri' => $uri)), 'info');
  }
  $remote = 'tcp://' . $conf['host'] . ':' . $conf['port'];
  if (substr($conf['host'], 0, 1) === '/') {
    $remote = 'unix://' . $conf['host'];
  }
  $errno = 0;
  $errstr = '';
  $fp = @stream_socket_client($remote, $errno, $errstr, 3);
  if (!$fp) {
    // The rendered settings chain is deployed on every box, store or not, so
    // a refused connection on a box with no server installed just means
    // nothing was ever cached -- do not raise a false alarm there.
    if (!is_file('/etc/valkey/valkey.conf') && !is_file('/etc/redis/redis.conf')) {
      drush_log(dt('VALKEY/PURGE no cache store on this box; nothing to purge for !uri', array('!uri' => $uri)), 'info');
      return TRUE;
    }
    drush_log(dt('VALKEY/PURGE could not connect to !remote (!err); stale cache keys for !uri may remain', array('!remote' => $remote, '!err' => $errstr, '!uri' => $uri)), 'warning');
    return FALSE;
  }
  stream_set_timeout($fp, 5);
  if ($conf['user'] === FALSE) {
    drush_log(dt('VALKEY/PURGE this account has no Valkey login of its own; stale cache keys for !uri may remain', array('!uri' => $uri)), 'warning');
    fclose($fp);
    return FALSE;
  }
  if ($conf['user'] !== '') {
    $reply = _provision_valkey_cmd($fp, array('AUTH', $conf['user'], $conf['pass']));
    if ($reply === FALSE || $reply['type'] !== 'status') {
      drush_log(dt('VALKEY/PURGE authentication failed; stale cache keys for !uri may remain', array('!uri' => $uri)), 'warning');
      fclose($fp);
      return FALSE;
    }
  }
  elseif ($conf['pass'] !== '') {
    $reply = _provision_valkey_cmd($fp, array('AUTH', $conf['pass']));
    if ($reply === FALSE || $reply['type'] !== 'status') {
      drush_log(dt('VALKEY/PURGE authentication failed; stale cache keys for !uri may remain', array('!uri' => $uri)), 'warning');
      fclose($fp);
      return FALSE;
    }
  }
  // Enumerate populated databases; INFO keyspace only lists dbs with keys.
  // A FALSE reply means the stream itself died (EOF/timeout) -- a broken
  // socket cannot be reused and continuing would silently no-op the whole
  // purge while reporting a clean store, so abort loudly instead. An error
  // REPLY (server alive, INFO renamed/restricted) keeps the standard-range
  // fallback: probing past the configured databases count is benign (see the
  // SELECT handling below).
  $dbs = array();
  $reply = $conf['user'] !== '' ? array('type' => 'own', 'value' => '')
    : _provision_valkey_cmd($fp, array('INFO', 'keyspace'));
  if ($reply === FALSE) {
    drush_log(dt('VALKEY/PURGE connection lost while enumerating databases; stale cache keys for !uri may remain', array('!uri' => $uri)), 'warning');
    fclose($fp);
    return FALSE;
  }
  if ($reply['type'] === 'own') {
    // The account's login reaches its own database only.
    $dbs = array($conf['db']);
  }
  elseif ($reply['type'] === 'bulk' && is_string($reply['value'])) {
    if (preg_match_all('/^db(\d+):/m', $reply['value'], $m)) {
      $dbs = $m[1];
    }
  }
  else {
    $dbs = range(0, 15);
  }
  $total = 0;
  $failed = FALSE;
  $use_del = FALSE;
  foreach ($dbs as $db_n) {
    $reply = _provision_valkey_cmd($fp, array('SELECT', (string) $db_n));
    if ($reply === FALSE) {
      // Stream died mid-run: nothing after this point would execute, so a
      // silent continue would report success on a purge that never happened.
      $failed = TRUE;
      drush_log(dt('VALKEY/PURGE connection lost at database !db; stale cache keys for !uri may remain', array('!db' => $db_n, '!uri' => $uri)), 'warning');
      break;
    }
    if ($reply['type'] !== 'status') {
      $select_err = is_string($reply['value']) ? $reply['value'] : '';
      if ($reply['type'] === 'error' && stripos($select_err, 'out of range') !== FALSE) {
        // Benign: the standard-range fallback probes past the server's
        // configured databases count (the shipped configs use 8 or 16).
        continue;
      }
      // Any other refusal (NOAUTH, NOPERM, LOADING, ...) refuses every
      // database the same way -- abort loudly rather than sweep 16 rejections
      // into a false all-clear.
      $failed = TRUE;
      drush_log(dt('VALKEY/PURGE database !db refused: !err; stale cache keys for !uri may remain', array('!db' => $db_n, '!err' => $select_err, '!uri' => $uri)), 'warning');
      break;
    }
    foreach ($prefixes as $prefix) {
      $n = _provision_valkey_purge_prefix($fp, $prefix, $use_del, $keep);
      if ($n === FALSE) {
        // Protocol/stream failure: the socket may be desynchronised, so no
        // later reply on it can be trusted -- abort the whole run.
        $failed = TRUE;
        drush_log(dt('VALKEY/PURGE scan failed in db !db for prefix !prefix; stale cache keys for !uri may remain', array('!db' => $db_n, '!prefix' => $prefix, '!uri' => $uri)), 'warning');
        break 2;
      }
      if ($n > 0) {
        $total += $n;
        drush_log(dt('VALKEY/PURGE removed !n stale cache keys in db !db (prefix !prefix) for !uri', array('!n' => $n, '!db' => $db_n, '!prefix' => $prefix, '!uri' => $uri)), 'success');
      }
    }
  }
  fclose($fp);
  if ($total === 0 && !$failed) {
    drush_log(dt('VALKEY/PURGE no stale cache keys found for !uri', array('!uri' => $uri)), 'info');
  }
  return $failed ? FALSE : TRUE;
}
