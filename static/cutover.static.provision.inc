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
 *     everything (site_files_with_mysqldump: the site folder, its files and
 *     private folders in place of their two links, every other link as a
 *     link, one classic dump), into the copy's record/ with a note of the
 *     codebase;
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
  if (!_provision_static_guard()) {
    return FALSE;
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
  // The rename takes a host name and nothing else, and it runs when the site
  // is gone: the name is judged here, before anything is deleted.
  if (_provision_static_host_name($target) === '') {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The name @uri is not a plausible domain name, and a static copy cannot take it.', array('@uri' => $target)));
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
  $why = _provision_static_identity_why('node', (string) drush_get_option('cutover_source_nid', ''), isset($meta['source_nid']) ? (string) $meta['source_nid'] : '');
  if ($why !== '') {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('@uri: @why.', array('@uri' => $target, '@why' => $why)));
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
  _provision_static_load_engine();
  $bounds = provision_static_bounds($target);
  $facts = _provision_static_db_facts($record['site_path'], time() + (int) $bounds['check_seconds'], (int) $bounds['max_items']);
  if ($facts['error'] !== '') {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The database of @uri does not open with its own credentials (!why).', array('@uri' => $target, '!why' => _provision_static_html(_provision_static_site_text($facts['error'])))));
  }
  $why = _provision_static_identity_why('database', (string) $facts['db_name'], isset($meta['source_db']) ? (string) $meta['source_db'] : '');
  if ($why !== '') {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('@uri: @why.', array('@uri' => $target, '@why' => $why)));
  }
  drush_set_option('static_source_db_bytes', $facts['bytes']);

  // Staleness, by the database's own dates.
  if ($facts['newest'] > 0 && !empty($meta['run_started']) && $facts['newest'] > (int) $meta['run_started'] && empty($accept['stale'])) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('Content of @uri changed on @date, after the copy was made: refresh the copy, or confirm the replacement with "stale".', array('@uri' => $target, '@date' => date('c', $facts['newest']))));
  }

  // A copy made before the site got its list for /user can hold pages from
  // there; a refresh leaves them out.
  if (empty($meta['user_list']) && _provision_static_user_list($target)) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('@uri keeps its /user pages for listed addresses, and the copy was made without that rule: refresh the copy first.', array('@uri' => $target)));
  }
  if (!empty($meta['user_list']) && !_provision_static_user_list($target)) {
    drush_log(dt('@uri no longer keeps its /user pages for listed addresses, and the copy was made while it did: the copy holds none of them.', array('@uri' => $target)), 'warning');
  }

  // The completeness check again, as it stands now.
  $live = _provision_static_door(
    isset($meta['fetch_host']) ? $meta['fetch_host'] : $target,
    isset($meta['fetch_scheme']) ? $meta['fetch_scheme'] : 'http',
    $record);
  if ($live === FALSE) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The name the copy was fetched from is not a host name; refresh the copy.'));
  }
  $live['user_list'] = !empty($meta['user_list']);
  $check = _provision_static_check(d()->site_path, $live, d()->uri, d()->options, $bounds);
  $refused = array();
  foreach (array('p2', 'p3', 'p4') as $p) {
    if ($check[$p]['result'] !== 'pass' && empty($accept[$p])) {
      $refused[] = dt('point @n (@result)', array('@n' => substr($p, 1), '@result' => $check[$p]['result']));
    }
    foreach (array_slice($check[$p]['list'], 0, 5) as $item) {
      drush_log(dt('Check !n: !item', array('!n' => substr($p, 1), '!item' => _provision_static_html(_provision_static_site_text($item)))), 'notice');
    }
  }
  if ($check['p1']['result'] !== 'pass') {
    drush_log(dt('Check 1: @n starting points have no page in the copy; shown, not enforced (an address can be gone from the site too).', array('@n' => $check['p1']['missing'])), 'warning');
  }
  // An alias passes only when its front page was compared and found the
  // same; one not compared for lack of time is refused as one that differs.
  foreach (explode(',', isset($meta['alias_fronts']) ? $meta['alias_fronts'] : '') as $front) {
    $cut = strrpos($front, ':');
    if ($cut === FALSE) {
      continue;
    }
    $alias = substr($front, 0, $cut);
    $verdict = substr($front, $cut + 1);
    if ($verdict !== 'same' && empty($accept['alias:' . $alias])) {
      $refused[] = ($verdict === 'differ')
        ? dt('the alias @alias answers with another front page', array('@alias' => $alias))
        : dt('the alias @alias was not compared', array('@alias' => $alias));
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

  // The last backup packs the site folder and its two stores, and keeps
  // every other link in them as a link. The site is deleted after it: what a
  // link leads to outside those folders would be in no backup of the site,
  // so the task stops first and names the link. A link to a place inside
  // them is no loss: the archive holds the link, and that place as every
  // backup of the site holds it (without the cache and temporary folders it
  // leaves out). The folders are walked here, following no link.
  $bad = _provision_static_backup_walk($record['site_path'], $source);
  if ($bad) {
    return drush_set_error('PROVISION_STATIC_CUTOVER_REFUSED', dt('The last backup of @uri cannot be shown to hold all of its files and no others: !list. A backup keeps a link as a link, without what it leads to: put the files themselves in the link\'s place, or remove the link. A folder the task cannot read must be opened for reading: a Backup of the site opens those the site itself closed in its files. What is not a file, a folder or a link must be removed. Then run Replace with static copy again.', array('@uri' => $target, '!list' => _provision_static_html(implode('; ', array_map('_provision_static_site_text', $bad))))));
  }

  // Room for the last backup: the site folder with its two stores, as the
  // archive packs them, and a dump of the database.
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
    $why = (drush_get_error() || !is_file($archive) || is_link($archive)) ? dt('the backup task failed') : _provision_static_archive_why($archive, _provision_static_backup_left_out());
    if ($why !== '') {
      if (is_file($archive) && !is_link($archive)) {
        @unlink($archive);
      }
      // tar's lines name the site's own files: text the site chose.
      return drush_set_error('PROVISION_STATIC_CUTOVER_FAILED', dt('The last backup of @uri cannot be used (!why); nothing was deleted.', array('@uri' => $source, '!why' => _provision_static_html(_provision_static_site_text($why)))));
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
    $lock_body = ($platform_root !== '') ? _provision_static_read_small($platform_root . '/composer.lock') : FALSE;
    if (is_string($lock_body)) {
      $lock = $record_dir . '/last-backup-' . $stamp . '.composer.lock';
      $old = umask(077);
      if (@file_put_contents($lock, $lock_body) === FALSE) {
        $lock = '';
      }
      umask($old);
    }
    $note = array(
      'The last backup of ' . $source . ', taken by Replace with static copy on ' . date('c') . '.',
      'Archive: ' . basename($archive) . ' (mode site_files_with_mysqldump: the site directory with its files, and database.sql).',
      'Database: ' . (string) _provision_static_meta_value($site_path, 'source_db'),
      'Platform: ' . $platform_root,
      'Core version: ' . _provision_static_core_version($platform_root),
      'Composer lock: ' . ($lock !== '' ? basename($lock) : 'none at the platform root, or not a regular file of at most 1 MiB'),
      '',
      'Deploy it again by hand, on that platform or one rebuilt from this note: save the site\'s alias on the platform with provision-save, run provision-deploy with this archive, --old_uri=' . $source . ' and --selected_backup_mode=site_files_with_mysqldump, then hosting-import the site.',
      'On Drupal 7 and Backdrop a deploy without --old_uri takes the old name for an empty one and rewrites the site\'s title and the paths in its content.',
      'The files and private folders come back inside the site directory; a link written with the full path of the account\'s store leads nowhere until they are in that store again.',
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

/**
 * What the last backup of a site would not hold, or cannot carry, of its
 * folder and its two stores, walked without following a link: a link that
 * leads outside them or nowhere (the archive keeps the link, not what it
 * leads to), anything that is not a regular file, a folder or a link, and a
 * folder the task cannot read (it cannot be proven). A link to a file or a
 * folder inside them is no finding: the archive holds the link, and once the
 * place it leads to, but for the cache and temporary folders every backup
 * leaves out.
 *
 * The two stores are those the archive packs in place of the files and
 * private links (provision_site_own_stores()), and of them only this site's
 * own: a link to another site's folder in the account's store is a finding.
 *
 * @return array
 *   One line per finding, at most 20.
 */
function _provision_static_backup_walk($site_path, $uri) {
  $site_path = rtrim((string) $site_path, '/');
  $bad = array();
  $top = realpath($site_path);
  if ($top === FALSE || !is_dir($top)) {
    return array(dt('@path is not a folder', array('@path' => $site_path)));
  }
  $roots = array($top);
  $skip = array();
  $packed = provision_site_own_stores($site_path);
  foreach (array('files', 'private') as $type) {
    $link = $site_path . '/' . $type;
    if (!is_link($link)) {
      continue;
    }
    $skip[$top . '/' . $type] = TRUE;
    $res = realpath($link);
    if ($res === FALSE || !isset($packed[$type]) || $packed[$type] !== $res || _provision_static_in_store($res) !== $uri . '/' . $type) {
      $bad[] = dt('@path is a link to @to, not to this site\'s @type store', array('@path' => $link, '@to' => (string) @readlink($link), '@type' => $type));
      continue;
    }
    $roots[] = $res;
  }
  foreach ($roots as $root) {
    $stack = array($root);
    while ($stack && count($bad) < 20) {
      $dir = array_pop($stack);
      $h = @opendir($dir);
      if ($h === FALSE) {
        $bad[] = dt('@path is a folder the task cannot read', array('@path' => $dir));
        continue;
      }
      while (($name = readdir($h)) !== FALSE && count($bad) < 20) {
        if ($name === '.' || $name === '..') {
          continue;
        }
        $path = $dir . '/' . $name;
        if (isset($skip[$path])) {
          continue;
        }
        $type = @filetype($path);
        if ($type === 'dir') {
          $stack[] = $path;
        }
        elseif ($type === 'link') {
          $to = realpath($path);
          if ($to === FALSE) {
            $bad[] = dt('@path is a link that leads nowhere', array('@path' => $path));
          }
          elseif (!_provision_static_under_any($to, $roots)) {
            $bad[] = dt('@path is a link to @to, outside the site\'s folder and its stores', array('@path' => $path, '@to' => $to));
          }
        }
        elseif ($type !== 'file') {
          $bad[] = dt('@path is a @type, not a file, a folder or a link', array('@path' => $path, '@type' => (string) $type));
        }
      }
      closedir($h);
    }
  }
  return $bad;
}

/**
 * Whether a resolved path is one of the folders or lies under one.
 */
function _provision_static_under_any($path, $folders) {
  foreach ($folders as $folder) {
    if ($path === $folder || strpos($path, rtrim($folder, '/') . '/') === 0) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * Where a folder of the account's files store lies in it: <site>/<folder>.
 *
 * The store is the one in the account's home, or its one on attached
 * storage, /mnt/<mount>/files/<account>/static/files, where the mount may
 * have any name.
 *
 * @param $folder
 *   A folder provision_site_own_stores() gave.
 */
function _provision_static_in_store($folder) {
  $home = rtrim((string) d('@server_master')->aegir_root, '/');
  $own = $home . '/static/files/';
  if (strpos($folder, $own) === 0) {
    return (string) substr($folder, strlen($own));
  }
  $mnt = '/files/' . basename($home) . '/static/files/';
  $at = strpos($folder, $mnt);
  return $at === FALSE ? '' : (string) substr($folder, $at + strlen($mnt));
}

/**
 * The folders a full backup of a Drupal or a Backdrop site leaves out by rule,
 * spelled as its archive names them, or NULL when the list is not there.
 */
function _provision_static_backup_left_out() {
  // Defined with the backup command, which this process has not loaded.
  if (!function_exists('drush_provision_drupal_provision_backup_get_exclusion_dirs') && function_exists('drush_command_include')) {
    drush_command_include('provision-backup');
  }
  if (!function_exists('drush_provision_drupal_provision_backup_get_exclusion_dirs')) {
    return NULL;
  }
  $dirs = array();
  foreach (drush_provision_drupal_provision_backup_get_exclusion_dirs('site_files_with_mysqldump') as $dir) {
    $dirs[] = './' . trim(preg_replace('#^\./#', '', $dir), '/');
  }
  return $dirs;
}

/**
 * Why the last backup's archive cannot be used, or ''.
 *
 * tar lists it with exit status zero, every member is a regular file, a
 * folder or a link under ./, and ./database.sql is among them. Read as a
 * stream: a large archive is never held in memory.
 *
 * @param string $archive
 *   The archive.
 * @param array|null $left_out
 *   The folders a full backup leaves out by rule (./files/css), or NULL to
 *   take any. tar leaves out the content of every folder that holds an
 *   exclude.tag, one of the site's own too, and the site is deleted next.
 */
function _provision_static_archive_why($archive, $left_out = NULL) {
  $types = 0;
  $h = @popen('tar -tvzf ' . escapeshellarg($archive) . ' 2>/dev/null', 'r');
  if ($h === FALSE) {
    return dt('tar could not be run');
  }
  $odd = '';
  $links = array();
  while (($line = fgets($h)) !== FALSE) {
    $types++;
    if ($odd === '' && strpos('-dlh', $line[0]) === FALSE) {
      $odd = rtrim($line);
    }
    // A link of that name is no tag to tar.
    if ($line[0] === 'l' && preg_match('#\s(\./(?:.*/)?exclude\.tag) -> #', $line, $m)) {
      $links[$m[1]] = TRUE;
    }
  }
  if (pclose($h) !== 0) {
    return dt('tar could not list it');
  }
  if ($odd !== '') {
    return dt('it holds a member that is not a file, a folder or a link: @line', array('@line' => $odd));
  }
  $names = 0;
  $dump = FALSE;
  $outside = '';
  $empty = '';
  $h = @popen('tar -tzf ' . escapeshellarg($archive) . ' 2>/dev/null', 'r');
  if ($h === FALSE) {
    return dt('tar could not be run');
  }
  while (($line = fgets($h)) !== FALSE) {
    $names++;
    $name = rtrim($line, "\n");
    if ($name === './database.sql') {
      $dump = TRUE;
    }
    if ($outside === '' && $name !== '.' && strpos($name, './') !== 0) {
      $outside = $name;
    }
    if ($outside === '' && preg_match('#(?:^|/)\.\.(?:/|$)#', $name)) {
      $outside = $name;
    }
    if ($empty === '' && $left_out !== NULL && basename($name) === 'exclude.tag' && !isset($links[$name]) && !in_array(dirname($name), $left_out, TRUE)) {
      $empty = dirname($name);
    }
  }
  if (pclose($h) !== 0) {
    return dt('tar could not list it');
  }
  if ($names !== $types || $names === 0) {
    return dt('tar listed it two ways that do not agree');
  }
  if ($outside !== '') {
    return dt('a member is not under ./: @name', array('@name' => $outside));
  }
  if ($empty !== '') {
    return dt('it holds the folder @name without its content, because of the file exclude.tag in that folder: remove that file, then run the task again', array('@name' => $empty));
  }
  if (!$dump) {
    return dt('it holds no ./database.sql');
  }
  return '';
}

/**
 * Why the site and its copy are not proven the same by one value, or ''.
 *
 * Both sides must name it, and alike: a value missing on either side is a
 * refusal, never a pass.
 *
 * @param string $what
 *   'node' (the panel's node id of the site) or 'database' (its name).
 * @param string $site
 *   The value the site has now.
 * @param string $copy
 *   The value the copy's record kept when it was made.
 */
function _provision_static_identity_why($what, $site, $copy) {
  if ($site === '' || $copy === '') {
    return dt('the site and the copy must both name the @what (the site names "@site", the copy "@copy"); make the copy again from the panel', array('@what' => $what, '@site' => $site, '@copy' => $copy));
  }
  if ($site !== $copy) {
    return dt('the copy was made of another @what ("@copy") than the site names now ("@site")', array('@what' => $what, '@site' => $site, '@copy' => $copy));
  }
  return '';
}
