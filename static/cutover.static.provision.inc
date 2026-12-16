<?php
/**
 * @file
 * The provision-static-cutover command: replace a site with its static copy.
 *
 * The Grav cutover's shape: checks, then the panel's own Delete of the site,
 * then a rename of the copy, both legs as real panel tasks run in this
 * process so the panel follows. It differs where a retiring production site
 * needs it:
 *
 *   - the copy is checked again (its last run complete, the completeness
 *     check, its age against the site's newest content, the front pages of
 *     the site's aliases), and a failed point is accepted only when the
 *     dialog's confirmation names it; an incomplete run never is;
 *   - the copy must be this site's: its record names the site's node and the
 *     database the site records, and that database opens with the site's own
 *     credentials;
 *   - the last backup of the site is taken here, in the mode that holds
 *     everything (site_files_with_mysqldump: links followed, one classic
 *     dump), into the copy's record/ with a note of the codebase;
 *   - the rename (static_rename) takes no backup of the copy and carries the
 *     site's aliases, redirection and basic authentication.
 *
 * The right to delete the site is checked by the panel in the task's access
 * callback and again when its form is sent; this command refuses to run
 * without the option that form sets.
 *
 * There is no rollback hook, as in the Grav cutover: each chained task
 * carries its own, and a site deleted by its Delete stays in its backups. A
 * run that stopped after the Delete finds the name free and goes on to the
 * rename.
 */

/**
 * The accepted failures named in the dialog's confirmation.
 */
function _provision_static_cutover_accepted() {
  $accept = array();
  foreach (explode(',', (string) drush_get_option('static_accept', '')) as $item) {
    $item = strtolower(trim($item));
    if ($item !== '') {
      $accept[$item] = TRUE;
    }
  }
  return $accept;
}

/**
 * Implements drush_hook_COMMAND_validate() (collapsed name).
 */
function drush_provision_static_cutover_validate($target_domain = NULL) {
  if (d()->type !== 'site' || !provision_platform_is_static(d())) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('provision-static-cutover runs on a static copy.'));
  }
  if (!drush_get_option('static_cutover_checked', FALSE)) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('Replace with static copy runs only from the panel, whose form checks the right to delete the site.'));
  }
  $meta = _provision_static_meta_read(d()->site_path);
  if (empty($meta['source_uri'])) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The copy has no record of the site it was made from.'));
  }
  $target = strtolower(ltrim((string) $target_domain, '@'));
  if ($target === '' || $target !== strtolower($meta['source_uri'])) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('This copy was made of @uri; it replaces no other site.', array('@uri' => $meta['source_uri'])));
  }
  if (strtolower((string) drush_get_option('static_confirm', '')) !== $target) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The name typed in the dialog does not match @uri.', array('@uri' => $target)));
  }
  if ($target === 'hostmaster' || $target === strtolower(d('@hostmaster')->uri)) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('Refusing to retire the hosting front-end.'));
  }
  if (!provision_refuse_cms_on_subdir_parent(d()->platform->web_server, $target, 'static copy')) {
    return FALSE;
  }
  $accept = _provision_static_cutover_accepted();

  // The copy itself: a complete last run, a check that passed or failed only
  // where the confirmation says.
  if (!isset($meta['run_end']) || $meta['run_end'] !== 'complete') {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The copy\'s last run was not complete (@end); run Make static copy until it is.', array('@end' => isset($meta['run_end']) ? $meta['run_end'] : '?')));
  }

  $source = drush_get_option('cutover_source', '');
  $source = is_string($source) ? strtolower(ltrim($source, '@')) : '';
  if ($source === '') {
    // Nothing holds the name: a re-run after the Delete. A leftover alias of
    // the name is tolerated only when every directory it names is gone.
    if (!_provision_grav_check_new_name_alias($target, 'PROVISION_STATIC_CUTOVER_REFUSED', d()->site_path)) {
      return FALSE;
    }
    drush_log(dt('No site holds @uri: the copy takes the name with a rename.', array('@uri' => $target)), 'ok');
    return;
  }
  if ($source !== $target) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The site to replace (@source) does not hold @uri.', array('@source' => $source, '@uri' => $target)));
  }
  $record = provision_sitealias_get_record('@' . $source);
  if (empty($record) || empty($record['site_path'])) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('@source has no backend context; run again without a source to take the free name.', array('@source' => $source)));
  }
  $source_nid = (string) drush_get_option('cutover_source_nid', '');
  if ($source_nid !== '' && !empty($meta['source_nid']) && $source_nid !== (string) $meta['source_nid']) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The copy was made of another site node than the one at @uri now.', array('@uri' => $target)));
  }
  if (isset($record['root']) && !empty($meta['source_root']) && rtrim($record['root'], '/') !== rtrim($meta['source_root'], '/')) {
    drush_log(dt('@uri is on another platform than when the copy was made (@then, now @now).', array('@uri' => $target, '@then' => $meta['source_root'], '@now' => $record['root'])), 'warning');
  }
  foreach ((array) (isset($record['aliases']) ? $record['aliases'] : array()) as $alias) {
    if (strpos((string) $alias, '/') !== FALSE) {
      return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('@uri answers at a subdirectory address (@alias) now; a static copy does not carry one.', array('@uri' => $target, '@alias' => $alias)));
    }
  }
  if (_provision_static_hosts_subdirs($target)) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('Other sites answer at subdirectory addresses of @uri; move them first.', array('@uri' => $target)));
  }

  // The database is the one the copy's record names, and it opens with the
  // site's own credentials.
  $facts = _provision_static_db_facts($record['site_path']);
  if ($facts['error'] !== '') {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The database of @uri does not open with its own credentials (@why).', array('@uri' => $target, '@why' => $facts['error'])));
  }
  if (!empty($meta['source_db']) && $facts['db_name'] !== $meta['source_db']) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('@uri records another database than when the copy was made.', array('@uri' => $target)));
  }
  drush_set_option('static_source_db_bytes', $facts['bytes']);

  // Staleness, by the database's own dates.
  if ($facts['newest'] > 0 && !empty($meta['run_started']) && $facts['newest'] > (int) $meta['run_started'] && empty($accept['stale'])) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('Content of @uri changed on @date, after the copy was made: refresh the copy, or confirm the replacement with "stale".', array('@uri' => $target, '@date' => date('c', $facts['newest']))));
  }

  // The completeness check again, as it stands now.
  _provision_static_load_engine();
  $live = _provision_static_door(
    isset($meta['fetch_host']) ? $meta['fetch_host'] : $target,
    isset($meta['fetch_scheme']) ? $meta['fetch_scheme'] : 'http',
    $record);
  $check = _provision_static_check(d()->site_path, $live, d()->uri, d()->options, provision_static_bounds($target));
  $refused = array();
  foreach (array('p2', 'p3', 'p4') as $p) {
    if ($check[$p]['result'] !== 'pass' && empty($accept[$p])) {
      $refused[] = dt('point @n (@result)', array('@n' => substr($p, 1), '@result' => $check[$p]['result']));
    }
    foreach (array_slice($check[$p]['list'], 0, 5) as $item) {
      drush_log(dt('Check @n: @item', array('@n' => substr($p, 1), '@item' => $item)), 'notice');
    }
  }
  if ($check['p1']['result'] !== 'pass') {
    drush_log(dt('Check 1: @n starting points have no page in the copy; shown, not enforced (an address can be gone from the site too).', array('@n' => $check['p1']['missing'])), 'warning');
  }
  foreach (explode(',', isset($meta['alias_fronts']) ? $meta['alias_fronts'] : '') as $front) {
    if (substr($front, -7) === ':differ') {
      $alias = substr($front, 0, -7);
      if (empty($accept['alias:' . $alias])) {
        $refused[] = dt('the alias @alias answers with another front page', array('@alias' => $alias));
      }
    }
  }
  _provision_static_meta_write(d()->site_path, array(
    'check_at' => time(),
    'check_p1' => $check['p1']['result'],
    'check_p2' => $check['p2']['result'],
    'check_p3' => $check['p3']['result'],
    'check_p4' => $check['p4']['result'],
  ));
  if ($refused) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The copy failed its check: @list. Refresh the copy, or confirm the replacement naming each failed point.', array('@list' => implode('; ', $refused))));
  }

  // Provision keeps a database another site names; say so before anything
  // is deleted.
  $pre_error = drush_get_context('DRUSH_ERROR_CODE', DRUSH_SUCCESS);
  $copy = d()->name;
  d('@' . $source, TRUE);
  $other = function_exists('_provision_db_other_site') ? _provision_db_other_site($facts['db_name']) : '';
  d($copy, TRUE);
  drush_set_context('DRUSH_ERROR_CODE', $pre_error);
  if ($other !== '') {
    drush_log(dt('The database @db stays: another site on this server names it too (@other). The Delete keeps it and its login.', array('@db' => $facts['db_name'], '@other' => $other)), 'warning');
  }

  // Room for the last backup: the site directory with its files store
  // followed, and a dump of the database.
  $need = (function_exists('provision_site_bytes') ? (float) provision_site_bytes($record['site_path'], TRUE) : 0) + (float) $facts['bytes'];
  $room = _provision_static_room(d()->site_path);
  if ($room !== -1 && $room < $need) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The last backup of @uri needs about @need MB and the disk has @room MB above the free space it keeps.', array('@uri' => $target, '@need' => round($need / 1048576), '@room' => round(max(0, $room) / 1048576))));
  }
}

/**
 * Implements drush_hook_COMMAND() (collapsed name).
 */
function drush_provision_static_cutover($target_domain = NULL) {
  $target = strtolower(ltrim((string) $target_domain, '@'));
  $source = drush_get_option('cutover_source', '');
  $source = is_string($source) ? strtolower(ltrim($source, '@')) : '';
  $copy_name = d()->name;
  $site_path = d()->site_path;
  $record_dir = _provision_static_record($site_path);
  $aliases_dir = drush_server_home() . '/.drush';
  $vhostd = (string) d('@server_master')->http_vhostd_path;
  // The copy's directory moves in the rename leg.
  drush_set_option('provision_save_config', FALSE);

  if ($source !== '') {
    $record = provision_sitealias_get_record('@' . $source);

    // 1. What carries over.
    if (_provision_static_carry_write($site_path, $record) === FALSE) {
      return drush_set_error('PROVISION_STATIC_CUTOVER_FAILED', dt('Could not write what carries over into the copy\'s record; nothing was changed.'));
    }

    // 2. The last backup, in the mode that holds everything.
    $stamp = date('Ymd.His');
    $archive = $record_dir . '/last-backup-' . $stamp . '.tar.gz';
    drush_log(dt('Taking the last backup of @uri, with its files and a dump of its database, into @file.', array('@uri' => $source, '@file' => $archive)), 'ok');
    provision_backend_invoke('@' . $source, 'provision-backup', array($archive), array('selected_backup_mode' => 'site_files_with_mysqldump'));
    $dump_found = is_file($archive) && drush_shell_exec('tar -tzf %s | grep -qx -e ./database.sql -e database.sql', $archive);
    if (drush_get_error() || !is_file($archive) || !$dump_found) {
      if (is_file($archive)) {
        @unlink($archive);
      }
      return drush_set_error('PROVISION_STATIC_CUTOVER_FAILED', dt('The last backup of @uri failed or holds no database dump; nothing was deleted.', array('@uri' => $source)));
    }
    @chmod($archive, 0600);
    $client = isset($record['client_name']) ? (string) $record['client_name'] : '';
    $clients_path = (string) d('@server_master')->clients_path;
    if ($client !== '' && $clients_path !== '') {
      // The backup task links each archive under the client's backups; this
      // one lives in the copy's record, which nothing but its tasks reads.
      $link = $clients_path . '/' . $client . '/backups/' . basename($archive);
      if (is_link($link)) {
        @unlink($link);
      }
    }
    $platform_root = isset($record['root']) ? (string) $record['root'] : '';
    $lock = '';
    if ($platform_root !== '' && is_file($platform_root . '/composer.lock') && !is_link($platform_root . '/composer.lock')) {
      $lock = $record_dir . '/last-backup-' . $stamp . '.composer.lock';
      @copy($platform_root . '/composer.lock', $lock);
      @chmod($lock, 0600);
    }
    $note = array(
      'The last backup of ' . $source . ', taken by Replace with static copy on ' . date('c') . '.',
      'Archive: ' . basename($archive) . ' (mode site_files_with_mysqldump: the site directory with its files, and database.sql).',
      'Database: ' . (string) _provision_static_meta_value($site_path, 'source_db'),
      'Platform: ' . $platform_root,
      'Core version: ' . _provision_static_core_version($platform_root),
      'Composer lock: ' . ($lock !== '' ? basename($lock) : 'none at the platform root'),
      '',
      'Deploy it again by hand, on that platform or one rebuilt from this note: save the site\'s alias on the platform with provision-save, run provision-deploy with this archive and --selected_backup_mode=site_files_with_mysqldump, then hosting-import the site.',
    );
    $old = umask(077);
    @file_put_contents($record_dir . '/last-backup-' . $stamp . '.txt', implode("\n", $note) . "\n");
    umask($old);
    _provision_static_meta_write($site_path, array(
      'last_backup' => basename($archive),
      'last_backup_bytes' => (string) filesize($archive),
      'last_backup_at' => time(),
    ));
    drush_log(dt('The last backup of @uri is @file (@mb MB).', array('@uri' => $source, '@file' => $archive, '@mb' => round(filesize($archive) / 1048576, 1))), 'ok');

    // 3. The site goes through the panel's own Delete.
    $source_vhost = ($vhostd !== '') ? $vhostd . '/' . $source : '';
    $vhost_probe = $source_vhost !== '' && is_file($source_vhost);
    drush_log(dt('Deleting @uri through the panel\'s Delete task.', array('@uri' => $source)), 'ok');
    provision_backend_invoke('@hostmaster', 'hosting-task', array('@' . $source, 'delete'), array('force' => TRUE));
    clearstatcache();
    if (drush_get_error()
      || is_file($aliases_dir . '/' . $source . '.alias.drushrc.php')
      || ($vhost_probe && is_file($source_vhost))) {
      return drush_set_error('PROVISION_STATIC_CUTOVER_FAILED', dt('The Delete of @uri did not complete; the copy was not renamed. The last backup is @file. Read the Delete task\'s log, then run Replace with static copy again.', array('@uri' => $source, '@file' => $archive)));
    }
    drush_log(dt('@uri is deleted; its name is free.', array('@uri' => $source)), 'ok');
  }

  // 4. The copy takes the name, through the panel's static_rename task.
  provision_backend_invoke('@hostmaster', 'hosting-task', array($copy_name, 'static_rename', 'new_uri=' . $target), array('force' => TRUE));
  clearstatcache();
  if (drush_get_error()
    || !is_file($aliases_dir . '/' . $target . '.alias.drushrc.php')
    || is_file($aliases_dir . '/' . ltrim($copy_name, '@') . '.alias.drushrc.php')
    || ($vhostd !== '' && !is_file($vhostd . '/' . $target))) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_FAILED', dt('The rename of the copy to @uri did not complete. If the site was deleted, it is in the last backup under the copy\'s record. Read the rename task\'s log, then run Replace with static copy again: with the name free it goes on to the rename.', array('@uri' => $target)));
  }
  drush_log(dt('The static copy answers at @uri.', array('@uri' => $target)), 'ok');
}

/**
 * One value of a copy's record.
 */
function _provision_static_meta_value($site_path, $key) {
  $meta = _provision_static_meta_read($site_path);
  return isset($meta[$key]) ? $meta[$key] : '';
}
