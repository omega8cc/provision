<?php
/**
 * @file
 * Migrate command implementation
 */

/**
 * Make sure we have a valid site being migrated, and that the file being migrated from exists
 *
 * Implementation of drush_hook_COMMAND_validate().
 */
function drush_provision_drupal_provision_migrate_validate($platform = NULL, $new_name = NULL) {
  // Backdrop migrate is not implemented in Phase 1; guard so this D-lineage
  // migrate never runs against a Backdrop site (it would clobber settings.php
  // with a legacy Drupal file). The Backdrop migrate fork lands in Phase 2.
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  // Here, not in the pre hook: the http pre hook takes the vhost down, and
  // every validate hook runs before any pre hook.
  provision_cron_long_wait('Migrate');
  // A Migrate that keeps the site's name verifies it through the panel
  // before its deploy, on the panel's record of the site; refused while that
  // record names another platform than the site is on, before this validate
  // changes anything (provision_refuse_stale_panel_record()).
  if ((is_null($new_name) || $new_name == d()->name) && !provision_refuse_stale_panel_record('migrate')) {
    return FALSE;
  }
  if (drush_drupal_major_version() >= 8) {
    // Lock Site-Local Drush if Unlocked
    provision_check_codebase_status();
    if (provision_drush_local_lock_needed()) {
      drush_log(dt('MIGRATE/LOCAL/DRUSH/LOCK with provision_lock_drush_local_vnd'), 'info');
      provision_lock_drush_local_vnd();
    }
  }
  // Refuse a migrate that cannot fit before its safety copy starts: the
  // copy and the unpacked site, plus a renamed site's own copy of the store
  // (provision_copy_task_space_preflight()).
  if (!provision_copy_task_space_preflight('migrate', $platform, $new_name)) {
    return FALSE;
  }
  // Refuse a target that cannot run on its command-line PHP before the
  // safety copy, not at its deploy (provision_cli_php_target_preflight()).
  if (!provision_cli_php_target_preflight('migrate', $platform, $new_name)) {
    return FALSE;
  }
  // A rename onto a name another site still holds is refused before the
  // store check below moves anything: it would point that site at the
  // renamed one (provision_refuse_live_site_at_new_name()). A rename, or a
  // move onto another platform, builds a site directory that is not there
  // yet: a folder at its path would be replaced and deleted. The site's own
  // directory, kept by a move on its own platform, is not refused
  // (provision_refuse_folder_at_new_name()).
  if (!provision_refuse_live_site_at_new_name('migrate', $new_name)) {
    return FALSE;
  }
  if (!provision_refuse_folder_at_new_name('migrate', $platform, $new_name)) {
    return FALSE;
  }
  // A site renamed by this migrate never inherits a files store still at
  // its new name: the store is set aside here, before the safety copy, or
  // the migrate is refused while it cannot be; a migrate that keeps its
  // name has no target to check (_provision_drupal_copy_target_store_check()).
  if (!_provision_drupal_copy_target_store_check('RENAME', $new_name)) {
    return FALSE;
  }
  drush_bootstrap(DRUSH_BOOTSTRAP_DRUPAL_SITE);
  // A strict move (provision_upgrade_strict()) reads the site's home and
  // login pages here, while it still serves: the pre hook is what takes it
  // offline and removes its vhost. The command hook compares them with the
  // same pages after the move. A rename ignores the option, and so does a
  // move that stays on the site's platform.
  if (drush_get_option('upgrade_strict', FALSE)) {
    if (provision_upgrade_strict($platform, $new_name)) {
      if (!drush_get_error()) {
        provision_upgrade_page_baseline();
      }
    }
    elseif (!is_null($new_name) && ($new_name != d()->name)) {
      drush_log(dt('UPGRADE/STRICT ignored: upgrade_strict applies only to a move that keeps the name of the site, and this one renames it.'), 'ok');
    }
    else {
      drush_log(dt('UPGRADE/STRICT ignored: upgrade_strict applies only to a move onto another platform; on its own platform the deploy replaces the site in place, and a failed check could put nothing back.'), 'ok');
    }
  }
}

/**
 * Make a backup before making any changes, and add extract the file we are restoring from
 *
 * Implementation of drush_hook_pre_COMMAND().
 */
function drush_provision_drupal_pre_provision_migrate($platform, $new_name = NULL) {
  // Backdrop migrate is not implemented in Phase 1; guard so this D-lineage
  // migrate never runs against a Backdrop site (it would clobber settings.php
  // with a legacy Drupal file). The Backdrop migrate fork lands in Phase 2.
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  // What the rollback puts back: a disabled site stays disabled.
  drush_set_option('migrate_source_enabled', (bool) d()->site_enabled);
  // One flow at a time owns the account's dump store and its flag: a
  // second waits here for the first to end (provision_internal_flag_set()).
  if (!provision_internal_flag_set('Adding Internal-DB-Backup Flag-File drush_provision_drupal_pre_provision_migrate')) {
    return FALSE;
  }
  // Set offline mode to true and re-generate the settings.php file.
  // This will write a $conf['site_offline'] = 1; to the settings.php file.
  drush_log(dt("Putting site under maintenance"));
  d()->site_enabled = FALSE;
  _provision_drupal_create_settings_file();
  drush_log(dt('Invoking drush provision-backup in drush_provision_drupal_pre_provision_migrate'));
  drush_invoke('provision-backup');
  provision_drupal_push_site();

  drush_set_option('old_platform', d()->platform->name);

  // If we are renaming the site, pick this up early.
  if (!is_null($new_name) && ($new_name != d()->name)) {
    drush_set_option('target_name', $new_name);
    drush_set_option('source_name', d()->uri);
  }
  else {
    drush_set_option('target_name', d()->name);

    // Detect if the platform stays the same.
    if (d()->platform->name == $platform) {
      drush_log('Replacing the existing site on the same platform');
      // deploying over existing site.
      drush_set_option('deploy_replace_site', TRUE);
    }
  }
}

/**
 * Remove the extracted site directory
 * Restore the vhost conf per the original platform
 *
 * Implementation of drush_hook_pre_COMMAND_rollback().
 */
function drush_provision_drupal_pre_provision_migrate_rollback($platform, $new_name = NULL) {
  // Backdrop migrate is not implemented in Phase 1; guard so this D-lineage
  // migrate never runs against a Backdrop site (it would clobber settings.php
  // with a legacy Drupal file). The Backdrop migrate fork lands in Phase 2.
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  // A site the command rollback kept on its target (the source was already
  // being retired) has nothing to bring back here: its settings and vhost are
  // the ones the target verify wrote, and writing them at the old path would
  // re-create a site directory there with no database behind it.
  $kept_on_target = drush_get_option('migrate_kept_on_target', FALSE);
  if (!$kept_on_target) {
    // Set site_offline to false and regenerate the config.
    drush_log(dt("Bringing site out of maintenance"));
    d()->site_enabled = true;
    _provision_drupal_create_settings_file();
    provision_drupal_push_site();
    // The target verify pointed the client's link at the copy the command
    // rollback removed: point it back at the site.
    _provision_client_create_symlink();
    // settings.php above is written without its offline flag either way, so a
    // later Enable is enough. The vhost, written below and by the http
    // rollback, is the one the site had: a site that was disabled before the
    // task keeps its address and its files closed.
    d()->site_enabled = (bool) drush_get_option('migrate_source_enabled', TRUE);
  }

  // Once the source is being retired, this package holds the only copy of its
  // pre-migrate database: keep it.
  if (drush_get_option('migrate_source_retiring', FALSE)) {
    drush_log(dt('Kept the migration site package @path: the source was being retired when the migrate failed.', array('@path' => drush_get_option('backup_file'))), 'warning');
  }
  else {
    $success = provision_file()->unlink(drush_get_option('backup_file'))
      ->succeed('Removed unused migration site package')
      ->fail('Could not remove unused migration site package');
  }
  // Belt: a crashed migrate must not leave the internal-backup flag behind -
  // a leftover one makes every later backup on the account skip the MyQuick
  // tmp_expim rotation and can leak a dump into a files-only archive.
  provision_internal_flag_clear('Internal-DB-Backup Flag-File in rollback');
  if (!$kept_on_target) {
    d()->service('http')->create_config('site');
    d()->service('http')->parse_configs();
  }
  // The site's cache namespaces are keyed by its name without a leading www.
  // (see _provision_valkey_purge_site()). On Drupal 8 and 9, and under a cache
  // module older than the one that keys each copy by its database, a copy
  // built under the same name or its www. twin shared the source's: what a
  // newer core wrote there does not unserialize under the old one, and the
  // site would fail on it until a flush. Purge every namespace under the
  // name, now that the vhost has been rewritten (or kept on the target). Only
  // a cache is lost, whichever copy the site is left on.
  $old_host = preg_replace('`^www\.`', '', strtolower(d()->uri));
  $new_host = is_null($new_name) ? $old_host : preg_replace('`^www\.`', '', strtolower(ltrim($new_name, '@')));
  if ($new_host == $old_host && is_array(drush_get_option('migrate_target_copy', NULL))) {
    _provision_valkey_purge_site(d()->uri);
  }
}

/**
 * Switch the migrate directories around now that we have the new db installed
 *
 * Implementation of drush_hook_COMMAND().
 */
function drush_provision_drupal_provision_migrate($platform, $new_name = NULL) {
  // Backdrop migrate is not implemented in Phase 1; guard so this D-lineage
  // migrate never runs against a Backdrop site (it would clobber settings.php
  // with a legacy Drupal file). The Backdrop migrate fork lands in Phase 2.
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }

  $target = drush_get_option('target_name');
  $options = array();
  $options = d()->options;
  $options['uri'] = d()->uri;

  // Before the verifies below: one of them can build the target's site
  // directory (see the rollback).
  provision_migrate_target_dir_probe($platform, $new_name);

  $aegir_root = d('@server_master')->aegir_root;
  $enable_fast_track = $aegir_root . '/static/control/FastTrack.info';

  if (!is_file($enable_fast_track)) {
    // If the site is migrated between platforms and not just renamed,
    // we should update the info collected about source and target platform first.
    // Note that we have to exclude Hostmaster platform from this extra verify.
    if (!provision_is_hostmaster_site() && drush_get_option('provision_verify_platforms_before_migrate', TRUE)) {
      if (!is_null(d($platform)->name) && (d($platform)->name != d()->platform->name)) {
        provision_backend_invoke('@hostmaster', 'hosting-task', array(d()->platform->name, 'verify'), array('force' => TRUE));
        sleep(5); // A small trick to avoid high load and race conditions.
        provision_backend_invoke('@hostmaster', 'hosting-task', array(d($platform)->name, 'verify'), array('force' => TRUE));
        sleep(5); // A small trick to avoid high load and race conditions.
      }
    }
  }

  if (!is_null($new_name) && ($new_name != d()->name)) {
    // Auto-disable Encryption on rename. The SSL key/cert is bound to the old
    // machine-name and is invalid for the new name; it must be re-created only
    // after the operator re-enables encryption for the new domain. The
    // front-end (hosting_migrate) persists this as the operator-visible state.
    $options['ssl_enabled'] = 0;
    unset($options['ssl_key']);
    drush_log(dt('[migrate] Encryption disabled for renamed site @name before final verify', array('@name' => $new_name)), 'info');

    $options['uri'] = ltrim($new_name, '@');
    $hash_name = drush_get_option('#name') ? '#name' : 'name';
    $options[$hash_name] = $new_name;
    $new_aliases = array();
    $old_aliases = (is_array($options['aliases'])) ? $options['aliases'] : FALSE;
    $pre_old_uri = ltrim(d()->uri, '@');
    $pre_new_uri = ltrim($new_name, '@');
    $raw_old_uri = preg_replace('/^www\./', '', $pre_old_uri);
    $raw_new_uri = preg_replace('/^www\./', '', $pre_new_uri);
    $www_old_uri = "www." . $raw_old_uri;
    $www_new_uri = "www." . $raw_new_uri;
    if (is_array($old_aliases) && !empty($old_aliases)) {
      foreach ($old_aliases as $alias) {
        drush_log(dt("LOG/RENAME old_aliases is @this", array('@this' => $alias)), 'info');
        // Rewrite only the alias which is exactly the old name's counterpart
        // variant; an unanchored str_replace() would mangle any custom alias
        // merely containing the old domain as a substring, e.g. on the
        // www.example.com => example.com rename shop.example.com would become
        // shop.www.example.com and my-example.com.pl => my-www.example.com.pl.
        if (!preg_match("/^www\./", $pre_old_uri) && preg_match("/^www\./", $pre_new_uri)) {
          $new_aliases[] = ($alias === $www_old_uri) ? $raw_new_uri : $alias;
        }
        elseif (preg_match("/^www\./", $pre_old_uri) && !preg_match("/^www\./", $pre_new_uri)) {
          $new_aliases[] = ($alias === $raw_old_uri) ? $www_new_uri : $alias;
        }
        elseif (!preg_match("/^www\./", $pre_old_uri) && !preg_match("/^www\./", $pre_new_uri)) {
          $new_aliases[] = ($alias === $www_old_uri) ? $www_new_uri : $alias;
        }
        elseif (preg_match("/^www\./", $pre_old_uri) && preg_match("/^www\./", $pre_new_uri)) {
          $new_aliases[] = ($alias === $raw_old_uri) ? $raw_new_uri : $alias;
        }
      }
      // A companion that is another site's name stays where it was: moved,
      // both vhosts would claim that name.
      $was_aliases = array_values($old_aliases);
      foreach ($new_aliases as $key => $alias) {
        if ($alias !== $was_aliases[$key] && $alias !== $pre_new_uri
          && file_exists(drush_server_home() . '/.drush/' . $alias . '.alias.drushrc.php')) {
          drush_log(dt('[migrate] Kept alias @was: @new is another site\'s name', array('@was' => $was_aliases[$key], '@new' => $alias)), 'notice');
          $new_aliases[$key] = $was_aliases[$key];
        }
      }
      $unique_aliases = array_unique($new_aliases); // Make sure there are no duplicates.
      $options['aliases'] = array(); // Reset original aliases array.
      $options['aliases'] = $unique_aliases; // Use rewritten aliases array.
      if (!is_null(d($platform)->name) && (d($platform)->name == d()->platform->name)) {
        drush_set_option('rename_only', TRUE);
        foreach ($new_aliases as $alias) {
          drush_log(dt("LOG/RENAME new_aliases is @this", array('@this' => $alias)), 'info');
        }
        foreach ($unique_aliases as $alias) {
          drush_log(dt("LOG/RENAME unique_aliases is @this", array('@this' => $alias)), 'info');
        }
      }
      drush_set_option('aliases', $unique_aliases);
    }
    else {
      $detected_aliases = provision_drupal_find_aliases();
      foreach ($detected_aliases as $alias) {
        drush_log(dt("LOG/RENAME detected_aliases is @this", array('@this' => $alias)), 'info');
      }
      drush_set_option('aliases', $detected_aliases);
    }
    // A same-platform rename onto the site's own current alias (the one-step
    // www/non-www swap) leaves sites.php mapping the NEW uri at the OLD site
    // directory until the final verify rewrites it. The provision-deploy
    // sub-process bootstraps the new uri through that stale mapping
    // (conf_path), loads the OLD site's drushrc.php into the 'site' scope,
    // imports the dump into the OLD database and writes the new settings.php
    // against it — the database drush_db_post_provision_migrate() then drops,
    // leaving the renamed site with no database at all. Drop that one record
    // before the deploy so the new uri resolves to its own site directory.
    // Platform moves are immune: the deploy bootstraps under the target
    // platform root, whose sites.php never mapped the source's aliases.
    if (!is_null(d($platform)->name) && (d($platform)->name == d()->platform->name)) {
      if (drush_drupal_major_version() >= 7) {
        $store = new Provision_Config_Drupal_Alias_Store(d()->name);
        $merged = $store->merged_records();
        if (isset($merged[$pre_new_uri]) && $merged[$pre_new_uri] == $pre_old_uri) {
          // maintain() before the drop: it re-keys this site's records from
          // the live alias set, so subdir aliases keep the slash-form keys
          // the template's slash->dot conversion expects — hand-unsetting
          // alone leaves them dot-keyed and the template nulls them out.
          $store->maintain();
          unset($store->records[$pre_new_uri]);
          unset($store->loaded_records[$pre_new_uri]);
          $store->write();
          d()->service('http')->sync($store->filename());
          drush_log(dt('[migrate] Dropped stale sites.php record @alias => @site before deploy', array('@alias' => $pre_new_uri, '@site' => $pre_old_uri)), 'info');
        }
      }
      else {
        // Pre-D7 alias symlink: sites/<alias> -> <uri>.
        $stale_link = d()->root . '/sites/' . $pre_new_uri;
        if (is_link($stale_link) && (readlink($stale_link) == $pre_old_uri)) {
          provision_file()->unlink($stale_link)
            ->succeed('Removed stale alias symlink @path before deploy')
            ->fail('Could not remove stale alias symlink @path');
          d()->service('http')->sync($stale_link);
        }
      }
    }
    // Warning: do not try to re-verify the original site here
    // even with backend-only verify, because it would create
    // (and never delete) duplicate vhost with old domain
    // and all aliases included - see issue #1067702.
  }
  else {

    $aegir_root = d('@server_master')->aegir_root;
    $enable_fast_track = $aegir_root . '/static/control/FastTrack.info';

    if (!is_file($enable_fast_track)) {

      // We have to exclude Hostmaster site from any extra verify steps.
      if (!provision_is_hostmaster_site()) {
        // We should update also the info collected about the site before running migrate task.
        // Doing this is safe only when the site is migrated with the same name - see issue #1067702.
        $local_uri_verify = '@' . d()->uri;
        // Encryption is not paused for the move. A save with ssl_enabled 0
        // never took effect (Provision_Context drops empty option values), so
        // the copy has always been verified with its encryption on; and a
        // pause that did take effect would make the next verify force a new
        // certificate. The re-enable that followed it ran a front-end verify,
        // which re-saved the context from a site record still naming the old
        // platform, and booted the old code against the cache namespace the
        // new copy had just filled.
        provision_backend_invoke('@hostmaster', 'hosting-task', array($local_uri_verify, 'verify'), array('force' => TRUE));
        // That verify re-saved the context from the site record: the copy
        // keeps its encryption settings, not the ones read when this task
        // began (they differ when Encryption changed while it was queued).
        unset($options['ssl_enabled'], $options['ssl_key']);
        sleep(5); // A small trick to avoid high load and race conditions.
      }
    }
  }
  $options['platform'] = $platform;
  $options['root'] = d($platform)->root;

  if ($profile = drush_get_option('profile', FALSE)) {
    $options['profile'] = $profile;
  }

  if ($db_server = drush_get_option('new_db_server', FALSE)) {
    $options['db_server'] = $db_server;
  }

  // The site folder under the docroot the target platform serves: a platform
  // recorded at its project folder keeps its code in web/ (or docroot/,
  // html/) below it, where the deploy writes the site, as Verify finds it.
  drush_set_option('new_site_path', provision_auto_fix_platform_root($options['root']) . "/sites/{$options['uri']}");

  // A rename's target context or site vhost that exists before this migrate
  // writes its own is not this migrate's to remove on a failure (see the
  // rollback below).
  provision_probe_new_name('migrate_target_preexisted', $target, $options['platform']);
  drush_invoke_process('@none', 'provision-save', array($target), $options);

  // Build an options array to pass to the deploy task. This allows injection
  // of data into the deploy task. See: https://www.drupal.org/node/2471805
  $deploy_options = array(
    'old_uri' => d()->uri,
    'strict' => 0,
    // The pre-hook put the site under maintenance; the copy stays there until
    // the deploy has updated its database (_provision_drupal_deploy_keeps_offline()).
    'provision_deploy_keep_offline' => TRUE,
  );
  // A strict move: the deploy fails on database updates that did not
  // complete. This array is the only way the option reaches the deploy; it
  // is never a context property and never set in the site scope, so no
  // alias and no drushrc.php carries it.
  if (provision_upgrade_strict($platform, $new_name)) {
    $deploy_options['upgrade_strict'] = TRUE;
  }
  // On Drupal 10, 11 and 12 the live site and a copy built under its name, or its
  // www. twin, have cache namespaces of their own (see
  // _provision_valkey_site_copy_prefix()). The deploy's purge spares the live
  // site's, which keeps its cache while the copy is built; once the copy has
  // taken over, the post hook removes it.
  $old_host = _provision_valkey_site_host(d()->uri);
  $new_host = is_null($new_name) ? $old_host : _provision_valkey_site_host(ltrim($new_name, '@'));
  if ($new_host === $old_host) {
    $source_ns = _provision_valkey_site_copy_prefix(d()->uri, drush_get_option('db_host', '', 'site'), drush_get_option('db_name', '', 'site'));
    if ($source_ns !== '') {
      $deploy_options['valkey_keep_prefix'] = $source_ns;
      drush_set_option('provision_migrate_source_ns', $source_ns);
    }
  }
  drush_command_invoke_all_ref('provision_deploy_options_alter', $deploy_options, 'migrate');

  // A verify above that failed fails the task, so it stops here, before the
  // deploy: the site's own verify is the canary that it still verifies, and
  // a copy built after it failed would only be taken away by the rollback.
  if (drush_get_error()) {
    return FALSE;
  }

  // The safety copy took its time; the unpacked copy must still fit.
  if (!provision_copy_task_space_recheck('Migrate of ' . d()->uri)) {
    return FALSE;
  }

  // What the deploy is about to create on the target (see the rollback).
  provision_target_copy_probe('migrate_target_copy', $options['root'], $options['uri'], isset($options['db_server']) ? $options['db_server'] : '');
  $deploy_result = provision_backend_invoke($target, 'provision-deploy', array(drush_get_option('backup_file')), $deploy_options);
  provision_target_copy_deployed('migrate_target_copy', $deploy_result);
  // The deploy came through: neither a failure in a later step nor an error
  // raised BEFORE the deploy must cost the built site its context -- and
  // drush_get_error() reports both alike, it is the process-wide sticky flag.
  // Keyed to the deploy's own error_status (0 == success), so a failed
  // pre-migrate platform verify cannot make the rollback delete a site that
  // exists (see provision_remove_unfinished_context()).
  if (is_array($deploy_result) && empty($deploy_result['error_status'])) {
    drush_set_option('migrate_target_deployed', TRUE);
  }
  if (!drush_get_error()) {
    drush_log(dt("Bringing site out of maintenance"));
    d()->site_enabled = TRUE;
    drush_set_option('provision_save_config', FALSE);
    provision_backend_invoke($target, 'provision-verify');

    // A strict move compares the home and login pages with what the validate
    // read before the move, and fails on a page that no longer answers as it
    // did (provision_upgrade_page_check()). Only after a verify that came
    // through: its errors integrate into this process. The wait: the verify
    // reloads the web server by a signal, and workers that still hold the
    // vhost of the old root would answer for the old code. Before the store
    // step below, which a strict move runs only while no error is set: a
    // failure raised after it would remove the copy and leave a store at
    // the site's name that the old site does not use.
    $strict = provision_upgrade_strict($platform, $new_name);
    if ($strict && !drush_get_error()) {
      sleep(5);
      provision_upgrade_page_check($options['uri'], drush_get_option('upgrade_page_baseline', NULL));
    }

    // Native files symlinking for the migrated/renamed site: give it its OWN
    // copy of files/private in its own store and re-symlink -- mirroring the
    // clone path (clone.provision.inc). A migrate deploys from a backup that
    // preserves the source symlink, so the target lands pointing its files/private
    // at the SOURCE (old-name) store; --force-unshare breaks that inherited
    // cross-name link, copies the data into the target's own static/files/<uri>
    // store, and repoints the in-site symlinks (a pre-existing store at the target
    // name is moved aside first). Without this the renamed site keeps plain dirs on
    // the platform partition and its store link is lost. The old-name store is
    // then set aside into static/files/.archived by the post hook (RENAME/STORE
    // lines), the way a delete does; the nightly sweep stays the safety net.
    // Delegated to the root autosymlink tool via its sudo wrapper; the verify above
    // wrote the vhost so the account auto-resolves. Warn-not-fail.
    if (!$strict || !drush_get_error()) {
      _provision_drupal_native_symlink($options['uri'], TRUE);
    }
  }
}

/**
 * Something went wrong
 *
 * Implementation of drush_hook_COMMAND_rollback().
 */
function drush_provision_drupal_provision_migrate_rollback($platform, $new_name = NULL) {
  // Backdrop migrate is not implemented in Phase 1; guard so this D-lineage
  // migrate never runs against a Backdrop site (it would clobber settings.php
  // with a legacy Drupal file). The Backdrop migrate fork lands in Phase 2.
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  $same_name = is_null($new_name) || ($new_name == d()->name);
  $outcome = provision_migrate_failure_outcome($same_name,
    drush_get_option('migrate_source_retiring', FALSE),
    drush_get_option('migrate_target_deployed', FALSE));
  // The source was already being retired: the copy is the site. Nothing below
  // may put the record back on a platform where the site is gone.
  if ($outcome === 'roll_forward') {
    _provision_drupal_migrate_roll_forward($platform, $new_name);
    return;
  }
  // A same-platform rename may have dropped the rename target's sites.php
  // record (pre-D7: its alias symlink) before invoking the deploy; a failed
  // deploy must not leave the source's alias routing incomplete. Rebuild the
  // full mapping from the source's still-unchanged alias set.
  if (!is_null($new_name) && ($new_name != d()->name)
    && !is_null(d($platform)->name) && (d($platform)->name == d()->platform->name)) {
    _provision_drupal_maintain_aliases();
  }
  $restored = drush_invoke_process('@none', 'provision-save', array(d()->name), array('platform' => drush_get_option('old_platform'), 'root' => NULL, 'uri' => NULL));
  if (!is_array($restored) || !empty($restored['error_status'])) {
    drush_log(dt('The rollback could not put @name back on @platform: its alias still names the root this migrate was moving it to.', array('@name' => d()->name, '@platform' => drush_get_option('old_platform'))), 'error');
  }
  // Under the same name the deploy's alias conversion (Drupal 10+) pointed the
  // site's yml alias at the target platform; convert again, so it follows the
  // drushrc alias the save above put back.
  if ((is_null($new_name) || ($new_name == d()->name)) && is_array(drush_get_option('migrate_target_copy', NULL))) {
    $aegir_root = d('@server_master')->aegir_root;
    $placeholder = $aegir_root . '/.drush/sites/' . ltrim(d()->name, '@') . '.site.yml';
    $drush10 = _provision_drush10_script();
    if (is_file($placeholder) && !is_link($placeholder) && $drush10 !== '') {
      // Removing the file is not what makes the converter redo the aliases:
      // given a destination, Drush 10.6.2 re-converts every alias on every
      // run, whatever the mtimes (see _provision_drush10_alias_convert()).
      // Removed, the file is written anew even when it was edited or lost
      // its checksum, which the converter otherwise keeps.
      // Only when some installed PHP can run the converter: a conversion
      // that cannot run must not cost the file (for a name with no dot it is
      // the alias record itself).
      list($drush10_php) = _provision_drush10_php($drush10);
      if ($drush10_php !== '') {
        provision_file()->unlink($placeholder);
      }
      _provision_drush10_alias_convert($aegir_root);
    }
  }
  // A rename wrote the target's context before the deploy; the deploy's own
  // rollback drops the half-built site, this drops the context it left (never
  // the source's, never a pre-existing one, never one of the source's alias
  // names -- the provision-save above rewrote those pointer files).
  if (!is_null($new_name) && ($new_name != d()->name)) {
    provision_remove_unfinished_context($new_name, 'migrate_target_preexisted', 'migrate_target_deployed');
  }
  // The copy the deploy built on the target. Under the same name the site
  // record went back to the old platform just above, so nothing points at the
  // copy whether or not its deploy completed. Under a new name a completed
  // deploy keeps the copy with its context. A task that failed before its
  // deploy may have had its verify build the target's directory.
  if ($outcome === 'remove_copy') {
    provision_remove_unfinished_target_copy('migrate_target_copy');
    provision_migrate_remove_verify_dir();
  }
  elseif ($outcome === 'keep_copy') {
    $record = drush_get_option('migrate_target_copy', NULL);
    if (is_array($record) && !empty($record['site_path'])) {
      drush_log(dt('The source was being retired when the migrate failed: the copy at @path is what is left of the site, and it is kept.', array('@path' => $record['site_path'])), 'warning');
    }
  }
}

/**
 * Finish a migrate forward after the source had begun to go.
 *
 * Called by the migrate rollback when a post hook failed once the source's
 * retirement had begun: its database drop attempted (a failed drop included,
 * the database then named and left in place) or its directory deleted (see
 * provision_migrate_failure_outcome()). The deploy and the target verify
 * completed, so the copy is a served site: the retirement the post hook did
 * not reach is finished, the site context is reloaded from the copy so the
 * task's result carries its database, profile and packages, and
 * migrate_kept_on_target tells the front end to record the site on the
 * target (hosting_migrate_hosting_migrate_task_rollback()). The record, the
 * vhost, the yml aliases and the client link stay as the deploy and the
 * verify left them; the pre rollbacks skip rewriting them at the old path.
 */
function _provision_drupal_migrate_roll_forward($platform, $new_name) {
  if (!drush_get_option('migrate_source_retired', FALSE)) {
    _provision_drupal_retire_migrate_source($new_name);
  }
  _provision_migrate_retire_extras($new_name);
  _provision_migrate_keep_on_target($platform);
}

/**
 * Retire the migrated site's source, the step of the migrate post hook.
 *
 * Deletes the source's sites.php records and its site directory (unless the
 * deploy replaced that directory in place); on a rename, sets the old name's
 * store aside and removes its drushrc alias, directory, records and client
 * link. Idempotent, so the migrate rollback can finish what a failed post
 * hook did not reach.
 */
function _provision_drupal_retire_migrate_source($new_name) {
  if (!drush_get_option('deploy_replace_site', FALSE)) {
    // we remove the aliases even if redirection is enabled as a precaution
    // if redirection is enabled, keep silent about errors
    _provision_drupal_delete_aliases();
    // The source is being retired: a later error must keep the copy.
    drush_set_option('migrate_source_retiring', TRUE);
    _provision_recursive_delete(d()->site_path);
    d()->service('http')->sync(d()->site_path);
  }

  if (!is_null($new_name) && ($new_name != d()->name)) {
    // Use correct context for cleanup operations.
    $source_name = drush_get_option('source_name');
    drush_log(dt("LOG/RENAME source_name is @this", array('@this' => $source_name)), 'info');
    // The renamed site has its own copy in its own store (the force-unshare
    // in the command hook); set the old-name store aside the way a delete
    // does, BEFORE the old alias goes (the wrapper proves ownership through
    // it). Never a deletion; a store named by a share control file stays,
    // with a warning.
    _provision_drupal_archive_static_store(ltrim(d()->uri, '@'), 'RENAME');
    // Remove the existing drush alias.
    $config = new Provision_Config_Drushrc_Alias(d()->name);
    $config->unlink();
    // Delete the old site directory.
    _provision_recursive_delete(d($source_name)->site_path);
    d()->service('http')->sync(d($source_name)->site_path);
    // Remove old site name aliases.
    _provision_drupal_delete_aliases();
    // Remove the symlink in the clients directory.
    _provision_client_delete_symlink();
  }
  drush_set_option('migrate_source_retired', TRUE);
}

/**
 * Delete the old site directory and recreate the settings file
 *
 * Implementation of drush_hook_post_COMMAND().
 */
function drush_provision_drupal_post_provision_migrate($platform, $new_name = NULL) {
  // Backdrop migrate is not implemented in Phase 1; guard so this D-lineage
  // migrate never runs against a Backdrop site (it would clobber settings.php
  // with a legacy Drupal file). The Backdrop migrate fork lands in Phase 2.
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  drush_set_option('installed', FALSE);

  _provision_drupal_retire_migrate_source($new_name);

  $rename_only = drush_get_option('rename_only');
  if ($rename_only) {
    // We run this extra tricky backend verify to avoid issue #1004526.
    if (!provision_is_hostmaster_site()) {
      drush_log(dt("LOG/RENAME new_uri is @this", array('@this' => $new_name)), 'info');
      $deploy_replace_site = drush_get_option('deploy_replace_site');
      drush_log(dt("LOG/RENAME deploy_replace_site is @this", array('@this' => $deploy_replace_site)), 'info');
      $final_aliases = drush_get_option('aliases');
      foreach ($final_aliases as $alias) {
        drush_log(dt("LOG/RENAME final_aliases is @this", array('@this' => $alias)), 'info');
      }
      provision_reload_config('site', drush_get_option('new_site_path', d($new_name)->site_path) . '/drushrc.php');
      d($new_name)->aliases = drush_set_option('aliases', $final_aliases);
      d($new_name)->write_alias();
      drush_set_option('aliases', drush_get_option('aliases'),  'site');
      drush_set_option('provision_save_config', false);
      provision_backend_invoke($new_name, 'provision-verify');
    }
  }
  else {
    // Load the config file of the newly migrated site and return it to hosting.
    provision_reload_config('site', drush_get_option('new_site_path', d()->site_path) . '/drushrc.php');
  }

  // The copy now serves the site: the source's cache namespace, spared while
  // the copy was built, is read by nothing any more. Never the copy's own,
  // should the two coincide.
  $source_ns = _provision_valkey_copy_namespace((string) drush_get_option('provision_migrate_source_ns', ''), d()->uri);
  if ($source_ns !== '' && $source_ns !== _provision_valkey_site_copy_prefix(d()->uri, drush_get_option('db_host', '', 'site'), drush_get_option('db_name', '', 'site'))) {
    _provision_valkey_purge_prefixes(array($source_ns), d()->uri);
  }

  $backup_path = d('@server_master')->backup_path;
  provision_internal_flag_clear('Internal-DB-Backup Flag-File in drush_provision_drupal_post_provision_migrate');
}
