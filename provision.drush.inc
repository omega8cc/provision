<?php
/**
 * @file
 * Provision Drush commands.
 *
 *
 * This module provides a framework for a Drupal site to manage and install new Drupal sites, using the command line
 * Drush utility.
 *
 * It allows for pluggable 'provisioning modules' that can extend and modify the tasks that are taken during installation.
 *
 * Each site has the following commands that can be run on it.
 *
 * Implemented :
 *   install - Install a new Drupal site. The install command uses 3 separate hooks to do its job,
 *             namely hook_pre_provision_install(), hook_provision_install() and hook_post_provision_install().
 *   verify  - Recreate all configuration files, to be in synch with changes in the front end. And test that they are correct.
 *   stats   - Return an associated array of site statistics. (implemented in provision_stats module, is thus optional)
 *   import  - Import the details of an already existing site into the provisioning framework.
 *             This command inspects the settings.php and generates the site.php file that the framework uses for configuration.
 *   backup  - Generates a tarball containing the sites directory, the site data configuration and the database dump.
 *             This allows the tarball to act as a 'site package', which can be redeployed on other installations,
 *             or used for an upgrade.
 *   disable - Disable an installed Drupal site. Changes the virtual host config file so that it redirects to provision_disabled_site_redirect_url
 *   enable  - Re-enable a site that has already been disabled. Recreates the virtual host file.
 *   delete  - In a site context: generates a back up of the site, and then removes all references to it.
 *             In a platform context: removes the platform and its vhost config from the server if no sites are currently running on it
 *   restore - Revert to a previous backup of the site.
 *
 *   deploy  - Accepts a site package (backup) as argument, and redeploys it, running the upgrade processes on it.
 *             Uses hook_provision_pre_upgrade(), hook_provision_upgrade() and hook_provision_post_upgrade() hooks,
 *             and allows clean roll back if any errors occur. Will include stringent checking of module versions,
 *             and allow unit tests to be run.
 *   lock    - Lock a platform so that sites cannot be provisioned on it. This does not disable or delete the platform
 *             nor any sites currently provisioned on it.
 *   unlock  - Unlock a platform so that sites can be provisioned on it.
 *
 *   login-reset - Generate a one-time login reset URL.
 */


/**
 * @defgroup provisiondrush Command line interface for Provision.
 * @{
 */
include_once('provision.inc');

/**
 * Implements hook_drush_init().
 */
function provision_drush_init() {
  // try to load the drush siterecoard (the "alias") into d
  // if a name is provided, it's because we're in provision-save so we
  // need to specify it because it's not loaded by drush
  $hash_name = drush_get_option('#name') ? '#name' : 'name';
  d(drush_get_option($hash_name, '@self', 'alias'), TRUE);
  // Make sure that the provision command is not being run as the root user.
  _provision_drush_check_user();
  // Abort the process if the load is too high.
  _provision_drush_check_load();
  // Refuse a task that adds a copy while its filesystems are out of inodes.
  _provision_drush_check_inodes();
  // Name the command-line PHP of this task process in the task log.
  _provision_drush_cli_php_report();
}

/**
 * Log which command-line PHP runs this provision command, and what chose it.
 *
 * On a BOA box the shell wrapper (websh) picks the PHP of every Drush
 * process the backend starts -- a line in ~/static/control/
 * cli-per-platform.info for the platform the process runs on, else the
 * phpNN.info switch, else cli.info -- and hands its reason to the process
 * as BOA_CLI_PHP_FROM, with anything wrong in that file as BOA_CLI_PHP_WARN.
 * Both go into the task log here, so every task shows the PHP it ran on and
 * the file that chose it. provision-save runs on no codebase and is left out.
 */
function _provision_drush_cli_php_report() {
  // Once per process: an in-process drush_invoke() (the backup a Clone,
  // Migrate, Restore or Delete takes) runs the init hooks again.
  static $done = FALSE;
  if ($done) {
    return;
  }
  $command = drush_get_command();
  if (empty($command['command']) || strpos($command['command'], 'provision-') !== 0
    || $command['command'] === 'provision-save') {
    return;
  }
  $done = TRUE;
  $from = getenv('BOA_CLI_PHP_FROM');
  if ($from === FALSE || $from === '') {
    $from = dt('not chosen by your control files (the BOA shell wrapper was paused or bypassed)');
  }
  $name = d()->name;
  $where = '';
  if (isset(d()->root) && is_string(d()->root) && d()->root !== '') {
    $where = d()->root;
    // Named as the shell wrapper names it in its notes and refusals.
    if (preg_match('#^/data/disk/[^/]+/static/(.+)$#', $where, $m)) {
      $where = 'static/' . $m[1];
    }
    elseif (preg_match('#^/data/disk/[^/]+/distro/(.+)$#', $where, $m)) {
      $where = '~/distro/' . $m[1];
    }
    $where = ' (' . $where . ')';
  }
  drush_log(dt('Command-line PHP @version for @name@where: @from', array(
    '@version' => PHP_VERSION,
    '@name' => $name,
    '@where' => $where,
    '@from' => $from,
  )), 'notice');
  $warn = getenv('BOA_CLI_PHP_WARN');
  if (is_string($warn) && $warn !== '') {
    foreach (explode("\n", $warn) as $line) {
      if (trim($line) !== '') {
        drush_log(trim($line), 'warning');
      }
    }
  }
}

/**
 * This will abort any process running drush provision commands if the
 * user running the command is root.
 */
function _provision_drush_check_user() {
  $command = drush_get_command();
  $name = posix_getpwuid(posix_geteuid());
  if (preg_match("/^provision-\b/", $command['command']) && $name['name'] == 'root') {
    return drush_set_error('PROVISION_IS_ROOT', dt('You are running the provision script as the root user. Exiting'));
  }
}

/**
 * This will abort any process running drush if the load is critical.
 *
 * Two kinds of process are never refused. provision-save only writes alias
 * files, and a rollback puts a context back with it: refused, the rollback
 * leaves the context on the platform it was moving to. And every process a
 * started hostmaster-migrate runs: the guard would stop the panel's move
 * halfway, at whichever step the load peaked. The hostmaster-migrate itself
 * is checked where it starts, before anything moves; there it waits for the
 * load to drop (up to PROVISION_PANEL_MOVE_WAIT seconds) instead of aborting
 * at once, since the run that started it would only fail.
 *
 * The move ends by starting the queue (hosting-resume, hosting-setup,
 * hosting-dispatch). The runners the dispatch forks are not the move: it
 * drops the mark before it forks them, so they and the tasks they run are
 * checked as always.
 *
 * @see provision_load_critical()
 */
function _provision_drush_check_load() {
  $command = drush_get_command();
  $name = isset($command['command']) ? $command['command'] : '';
  $moving = (getenv('PROVISION_PANEL_MOVE') === '1');
  if ($moving && ($name === 'hosting-dispatch' || $name === 'hosting-queued')) {
    putenv('PROVISION_PANEL_MOVE');
    return;
  }
  if ($name === 'provision-save' || $moving) {
    return;
  }
  $load = sys_getloadavg();
  if ($name === 'hostmaster-migrate') {
    $waited = 0;
    while (provision_load_critical($load) && $waited < PROVISION_PANEL_MOVE_WAIT) {
      if ($waited === 0) {
        drush_log(dt('load on system too heavy (@load): the panel move waits for it to drop, up to @max seconds', array('@load' => join(' ', $load), '@max' => PROVISION_PANEL_MOVE_WAIT)), 'warning');
      }
      sleep(15);
      $waited += 15;
      $load = sys_getloadavg();
    }
    if (!provision_load_critical($load)) {
      if ($waited > 0) {
        drush_log(dt('load dropped to @load after @sec seconds: the panel move starts', array('@load' => join(' ', $load), '@sec' => $waited)), 'notice');
      }
      // Inherited by every process this move starts.
      putenv('PROVISION_PANEL_MOVE=1');
      return;
    }
  }
  if (provision_load_critical($load)) {
    drush_set_error('PROVISION_OVERLOAD', dt("load on system too heavy (@load), aborting", array('@load' => join(" ", $load))));
    exit(1);
  }
}

/**
 * Refuse a task that adds a copy of a site or a codebase while a filesystem
 * it writes to has more than 90% of its inodes in use.
 *
 * Every file takes an inode: a filesystem out of them fails every write as
 * "No space left on device" while df -h still shows free space, and a task
 * that runs into that leaves a half-written copy on a box whose services can
 * no longer write either. BOA's upgrades, backups and migration tools refuse
 * at the same line. Delete, Verify, Backup and the other tasks still run,
 * because they are how the inodes come back (the nightly frees an account's
 * empty platforms through Delete tasks). A platform Verify that builds its
 * codebase from a makefile is the exception: it adds a whole codebase. The
 * hostmaster's own upgrade, the build of its new platform included (marked
 * by hostmaster-migrate and hostmaster-install), is the Octopus or Barracuda
 * run's to judge, and
 * /data/conf/disable_space_preflight.cnf turns this off with the copying
 * tasks' space checks.
 */
function _provision_drush_check_inodes() {
  static $copying = array(
    'provision-install',
    'provision-clone',
    'provision-migrate',
    'provision-restore',
    'provision-deploy',
    'provision-backdrop-upgrade',
    'provision-backdrop-d6-upgrade',
    'provision-grav-upgrade',
    'provision-grav-copy-upgrade',
    'provision-grav-rename',
    'provision-txp-upgrade',
    'provision-txp-rename',
    'provision-static-copy',
  );
  $command = drush_get_command();
  if (empty($command['command'])) {
    return TRUE;
  }
  if (!in_array($command['command'], $copying, TRUE)
    && !($command['command'] === 'provision-verify' && _provision_verify_builds_platform()
      && !drush_get_option('hostmaster_platform_build', FALSE))) {
    return TRUE;
  }
  if (is_file('/data/conf/disable_space_preflight.cnf')) {
    return TRUE;
  }
  if (function_exists('provision_is_hostmaster_site') && provision_is_hostmaster_site()) {
    return TRUE;
  }
  $paths = array('/');
  $home = getenv('HOME');
  if (is_string($home) && $home !== '') {
    $paths[] = $home;
  }
  if (isset(d()->root) && is_string(d()->root) && d()->root !== '') {
    $paths[] = d()->root;
  }
  $seen = array();
  foreach ($paths as $path) {
    $device = provision_path_device($path);
    if ($device === FALSE || isset($seen[$device])) {
      continue;
    }
    $seen[$device] = TRUE;
    $in = provision_path_inodes($path);
    if ($in === FALSE) {
      continue;
    }
    if ($in['used'] * 100 > $in['total'] * 90) {
      return drush_set_error('PROVISION_INSUFFICIENT_INODES', dt('@pct% of the inodes on the filesystem holding @path are in use (@free free), above 90%: every file takes an inode, so a filesystem runs out of them while df -h still shows free space (df -i shows them). This task adds files and was refused before writing any; free inodes first (Delete tasks still run: removing unused platforms and sites frees them), or /data/conf/disable_space_preflight.cnf turns this check off', array(
        '@pct' => (int) ceil($in['used'] * 100 / $in['total']),
        '@path' => $in['path'],
        '@free' => number_format($in['free'], 0, '.', ','),
      )));
    }
  }
  return TRUE;
}

/**
 * Whether this Verify builds a platform's codebase from its makefile: the
 * platform's root does not exist yet and a makefile is on record, so the
 * Verify runs drush make (platform/verify.provision.inc).
 */
function _provision_verify_builds_platform() {
  if (d()->type !== 'platform') {
    return FALSE;
  }
  $root = d()->root;
  if (empty(d()->makefile) || !is_string($root) || $root === '') {
    return FALSE;
  }
  return !file_exists($root);
}

/**
 * Whether this process was started for $command itself.
 *
 * A task's own safety copy runs the backup command in the same process
 * (drush_invoke), which makes it the current command; the command line that
 * started the process, which Drush keeps in its argv context, still names
 * the task. Every safety copy provision itself makes is run that way.
 */
function provision_task_is_top_level($command) {
  $argv = drush_get_context('argv');
  return is_array($argv) && in_array($command, $argv, TRUE);
}

/**
 * Whether this provision-backup is a Backup task of its own, the one the
 * task queue runs: the process was started for provision-backup, and its
 * mode came from the backup mode control file, which the queue writes for
 * every Backup task it runs. Call it after provision_backup_mode_resolve().
 *
 * A task that starts its safety copy as a process of its own passes the
 * mode as an option (the Update task's and the utf8mb4 conversion's copies)
 * or none at all (a Sync's copy of its destination); like the copies made
 * in the task's own process, each is that task's to size. So is a
 * provision-backup run by hand.
 */
function provision_backup_is_own_task() {
  return provision_task_is_top_level('provision-backup') && defined('AEGIR_BACKUP_MODE_CTRL_READ');
}

/**
 * Implements drush_hook_COMMAND_validate() for provision-migrate.
 *
 * A Migrate's safety copy and deploy use the account's shared dump store and
 * its flow flag (provision_internal_flag_set()), so the store is taken here,
 * before any pre hook: the web server's pre hook takes the site's vhost away,
 * and a task that waited for another one after that would leave its site
 * without it for the whole wait.
 */
function drush_provision_migrate_validate() {
  return _provision_expim_flow_validate();
}

/**
 * Implements drush_hook_COMMAND_validate() for provision-restore.
 *
 * The same as a Migrate's (drush_provision_migrate_validate()).
 */
function drush_provision_restore_validate() {
  return _provision_expim_flow_validate();
}

/**
 * Takes the shared dump store for the flow this task runs.
 */
function _provision_expim_flow_validate() {
  $command = drush_get_command();
  if (!provision_expim_lock('flow', empty($command['command']) ? '' : dt('this @command', array('@command' => $command['command'])))) {
    return FALSE;
  }
  return TRUE;
}

/**
 * Implementation of hook_drush_command().
 */
function provision_drush_command() {
  $items['provision-save'] = array(
    'description' => dt('Save Drush alias'),
    'arguments' => array(
      '@context_name' => 'Context to save',
    ),
    'options' => array_merge(array(
      'context_type' => 'server, platform, or site; default server',
      'delete' => 'Remove the alias.'),
      Provision_Context_server::option_documentation(),
      Provision_Context_platform::option_documentation(),
      Provision_Context_site::option_documentation()),
    // we should populate from all known contexts, unfortunately we don't
    // enumerate them yet... see https://drupal.org/node/1972286
    'allow-additional-options' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH,
  );
  $items['provision-install'] = array(
    'description' => dt('Provision a new site using the provided data.'),
    'examples' => array(
      'drush @site provision-install' => 'Install the site as defined by the site Drush alias generated with provision-save.',
    ),
    'options' => array(
      'client_email' => dt('The email address of the client to use.'),
      'profile' => dt('The profile to use when installing the site.'),
      'force-reinstall' => dt('Delete the sites database and files, before attempting to install.'),
    ),
    'allow-additional-options' => TRUE,
    // Dispatch at the Drush level and bootstrap the platform root inside the
    // validate hook (platform/install.provision.inc), as provision-verify,
    // provision-dlock and provision-dunlock do. A root bootstrap at dispatch
    // on a platform whose site-local Drush is unlocked loads the platform's
    // typed symfony/console before Drush 8 declares its DrushInputAdapter,
    // and the task dies with "getFirstArgument() must be compatible with
    // InputInterface::getFirstArgument(): ?string" before any hook can
    // re-lock the platform (omega8cc/boa#1943).
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-install-backend'] = array(
    'description' => dt('Provision a new site using the provided data.'),
    'options' => array(
      'client_email' => dt('The email address of the client to use.'),
    ),
    'allow-additional-options' => TRUE,
    'hidden' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_SITE
  );

  $items['provision-import'] = array(
    'description' => dt('Turn an already running site into a provisioned site.'),
    'options' => array(
      'client_email' => dt('The email address of the client to use.'),
    ),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-import' => 'Import the site as defined by the site Drush alias generated with provision-save.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-backup'] = array(
    'optional arguments' => array('backup-file' => dt('The file to save the backup to. This will be a gzipped tarball.')),
    'options' => array(
      'provision_backup_suffix' => dt('Set the extension for the backupfile, compression is derived from this (default: ".tar.gz"'),
    ),
    'description' => dt('Generate a back up for the site.'),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-backup' => 'Back up the site as defined by the site Drush alias generated with provision-save.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-enable'] = array(
    'description' => 'Enable a disabled site.',
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-enable' => 'Enable the site as defined by the site Drush alias generated with provision-save.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );
  $items['provision-disable'] = array(
    'arguments' => array('domain.com' => dt('The domain of the site to disable (only if disabled).')),
    'description' => 'Disable a site.',
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-disable' => 'Disable the site as defined by the site Drush alias generated with provision-save.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-lock'] = array(
    'description' => 'Lock a platform from having any other sites provisioned on it.',
    'examples' => array(
      'drush @platform provision-lock' => 'Lock the platform as defined by the platform Drush alias generated with provision-save.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-unlock'] = array(
    'description' => 'Unlock a platform so that sites can be provisioned on it.',
    'examples' => array(
      'drush @platform provision-unlock' => 'Unlock the platform as defined by the platform Drush alias generated with provision-save.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-dlock'] = array(
    'description' => 'Lock a platform local Drush.',
    'examples' => array(
      'drush @platform provision-dlock' => 'Lock the platform local Drush as defined by the platform Drush alias generated with provision-save.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-dunlock'] = array(
    'description' => 'Unlock a platform local Drush.',
    'examples' => array(
      'drush @platform provision-dunlock' => 'Unlock the platform local Drush as defined by the platform Drush alias generated with provision-save.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  // Revert-artifact leftover management: a deploy/restore/migrate that
  // aborts mid-swap strands sites/<name>.restore on the platform — a syndrome
  // shared by Drupal and Backdrop alike, so the pair lives here in the general
  // layer. provision-leftover-import inspects such a leftover (so the frontend
  // can register a purgeable pseudo-site record for it); provision-leftover-
  // purge removes it (directory + orphan copy database) on demand. Both run on
  // any platform context; neither declares or performs a CMS bootstrap (file
  // ops + regex parsing only). Hook functions in
  // import.leftover.provision.inc / purge.leftover.provision.inc.
  $items['provision-leftover-import'] = array(
    'description' => dt('Inspect a revert-artifact leftover (sites/<site>.restore or .original) on this platform and report its facts to the frontend. Read-only.'),
    'arguments' => array(
      'leftover' => dt('The leftover directory name under sites/ (must end in .restore or .original).'),
    ),
    'examples' => array(
      'drush @platform_example provision-leftover-import example.com.restore' => 'Report the facts of the stranded example.com.restore directory.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );
  $items['provision-leftover-purge'] = array(
    'description' => dt('Delete a revert-artifact leftover (sites/<site>.restore or .original) from this platform, dropping its orphan copy database when it is provably unused.'),
    'arguments' => array(
      'leftover' => dt('The leftover directory name under sites/ (must end in .restore or .original).'),
    ),
    'options' => array(
      'leftover_db_name' => dt('The database name recorded at expose time; the drop only happens when it matches a fresh re-parse of the leftover settings.php.'),
      'leftover_db_host' => dt('The database host recorded at expose time; the drop only happens when it matches a fresh re-parse of the leftover settings.php.'),
      'leftover_db_server' => dt('Context name of the db server to drop the orphan database on (e.g. server_master). No database is touched when omitted.'),
    ),
    'examples' => array(
      'drush @platform_example provision-leftover-purge example.com.restore' => 'Remove the stranded example.com.restore directory (and its orphan copy database when safe).',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-verify'] = array(
    'aliases' => array('v', 'pv', 'verify'),
    'arguments' => array('domain.com' => dt('The domain of the site to verify).')),
    'description' => 'Verify that the provisioning framework is correctly installed.',
    'examples' => array(
      'drush @site provision-verify' => 'Verify the site as defined by the site Drush alias generated with provision-save.',
      'drush @platform provision-verify' => 'Verify the platform as defined by the platform Drush alias generated with provision-save.',
    ),
    'options' => array(
      'working-copy' => array(
        'description' => dt('Keep VCS files when building the a platform using Drush make.'),
        'hidden' => TRUE,
      ),
      'override_slave_authority' => array(
        'description' => dt('Push the site specific files directory to a slave. This overrides the slaves authority.'),
      ),
      'hostmaster_platform_build' => array(
        'description' => dt('Set by hostmaster-migrate and hostmaster-install for the panel\'s new platform: its build is not held to the inode gate.'),
        'hidden' => TRUE,
      ),
    ),
    'allow-additional-options' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-restore'] = array(
    'description' => 'Restore the site to a previous backup. This will also generate a backup of the site as it was.',
    'arguments' => array(
      'site_backup.tar.gz' => dt('The backup to restore the site to.')),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-restore ~/backups/some_site.tar.gz' => 'Restore the site to the backup in ~/backups/some_site.tar.gz.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-deploy'] = array(
    'description' => 'Deploy an existing backup to a new url.',
    'arguments' => array(
      'site_backup.tar.gz' => dt('The backup to deploy.')),
    'options' => array(
      'old_uri' => dt('Old site uri to replace in references to sites/example.com/files/ in the database content.)'),
    ),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-deploy ~/backups/some_site.tar.gz' => 'Deploy the site as defined by the site Drush alias, from the backup in ~/backups/some_site.tar.gz.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-migrate'] = array(
    'description' => 'Migrate a site between platforms.',
    'arguments' => array(
      '@platform_name' => dt('The Drush alias of the platform.')),
    'options' => array(
      'profile' => dt('The Drupal profile to use.')),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-migrate @platform_name' => 'Migrate the site as defined by the Drush alias, to the platform as defined by the platform\'s Drush alias',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-clone'] = array(
    'description' => 'Clone a site between platforms.',
    'arguments' => array(
      '@new_site' => dt('The Drush alias of the new site as generated by provision-save.'),
      '@platform_name' => dt('The Drush alias of the platform to clone the site onto.')),
    'options' => array(
      'profile' => dt('The Drupal profile to use.')),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-clone @new_site @platform_name' => 'Clone the original site to the new site on a platform',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-delete'] = array(
    'description' => 'Delete a site or platform.',
    'options' => array(
      'force' => dt('Force deletion.')),
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-delete' => 'Delete the site as defined by the site Drush alias generated with provision-save.',
    ),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-login-reset'] = array(
    'description' => 'Generate a one-time login reset URL.',
    'allow-additional-options' => TRUE,
    'examples' => array(
      'drush @site provision-login-reset' => 'Generate a one-time login reset URL for the site as defined by the site Drush alias generated with provision-save.',
    ),
    // The platform root is bootstrapped in a hook: provision_task_root_bootstrap().
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['provision-backup-delete'] = array(
    'description' => 'Delete a backup file.',
    'arguments' => array('backup-file' => dt('The backup file to delete. This will be a gzipped tarball.')),
    'required-arguments' => TRUE,
    'examples' => array(
      'drush @site provision-backup-delete /path/to/site_backup.tgz' => 'Delete a backup of this site as defined by the site Drush alias generated with provision-save.',
    ),
    'allow-additional-options' => TRUE,
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH
  );

  $items['hostmaster-migrate'] = array(
    'description' => dt('Migrate an instance of the Hostmaster front end to a new platform'),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_ROOT,
    'arguments' => array(
      'example.com' => dt('The name of the site to migrate'),
      '/path/to/platform' => dt('The platform to migrate the site to.'),
    ),
    'options' => array(
      'http_service_type' => dt('Webserver type to configure (default: %webserver)', array('%webserver' => 'apache')),
      'makefile' => dt('The makefile used to create the hostmaster platform (default: %makefile)', array('%makefile' => dirname(__FILE__). '/aegir.make')),
      'working-copy' => dt('Keep VCS files when building the hostmaster platform using Drush make.')
    ),
  );

  $items['hostmaster-install'] = array(
    'description' => dt('Install and verify the Hostmaster frontend.'),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH,
    'arguments' => array(
      'example.com' => dt('The URL of the site to install, optional (default: %host).', array('%host' => provision_fqdn())),
    ),
    'options' => array
    (
     'http_service_type' => dt('Webserver type to configure (default: %webserver)', array('%webserver' => 'apache')),
     'aegir_db_host' => dt('Database host to connect to (default: %host)', array('%host' => 'localhost')),
     'aegir_db_user' => dt('Database user to connect as (default: %user)', array('%user' => 'root')),
     'aegir_db_pass' => dt('Database password to use'),
     'aegir_db_port' => dt('Database port to use (default: %port)', array('%port' => '3306')),
     'aegir_db_grant_all_hosts' => dt('Allow connection from arbitrary web hosts. (Default: FALSE)'),
     'client_email' => dt('Email of the first client to create in the frontend'),
     'client_name' => dt('Name of the first client to create in the frontend (default: %user)', array('%user' => 'admin')),
     'makefile' => dt('The makefile used to create the hostmaster platform (default: %makefile)', array('%makefile' => dirname(__FILE__). '/aegir.make')),
     'aegir_host' => dt('Fully qualified domain name of the local server (default: %fqdn)', array('%fqdn' => provision_fqdn())),
     'script_user' => dt('User to run the backend as (default: %user)', array('%user' => provision_current_user())),
     'web_group' => dt('Group the webserver is running as (default: %group)', array('%group' => _provision_default_web_group())),
     'http_port' => dt('Port the webserver is running on (default: %port)', array('%port' => '80')),
     'version' => dt('The version of this released. (default: %version)', array('%version' => provision_version())),
     'aegir_root' => dt('Install aegir in this home directory (default: %home). Do not change unless you know what you are doing.', array('%home' => drush_server_home())),
     'root' => dt('Install the frontend in this directory (default: %home/hostmaster-%version).', array('%home' => drush_server_home(), '%version' => provision_version())),
     'backend-only' => dt('Install just the backend, and not the frontend UI.'),
     'working-copy' => dt('Keep VCS files when building the hostmaster platform using Drush make.')
     ),
  );

  $items['hostmaster-uninstall'] = array(
    'description' => dt('Uninstall the Hostmaster frontend.'),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUPAL_SITE,
    'options' => array
    (
     'all' => dt('Destroy *ALL* sites managed by the Aegir frontend'),
     ),
  );

  $items['backend-parse'] = array(
    'description' => dt('Parse the output of --backend commands to a human readable form'),
    'bootstrap' => DRUSH_BOOTSTRAP_DRUSH,
  );

  return $items;
}

function drush_provision_save($alias = NULL) {
  if (drush_get_option('delete', FALSE)) {
    // remove an existing alias
    $config = new Provision_Config_Drushrc_Alias($alias);
    $config->unlink();
  }
  else {
    // trigger additional logic that should happen only on save.
    d($alias)->type_invoke('save');
    // create or update the record
    d($alias)->write_alias();
  }
}

function drush_provision_verify() {
  provision_backend_invoke(d()->name, 'provision-save');
  d()->command_invoke('verify');
}

/**
 * Bootstrap the platform root for a task that dispatches at the Drush level.
 *
 * A command declared at DRUSH_BOOTSTRAP_DRUPAL_ROOT has Drush 8 register the
 * platform's autoloader before its own console adapters are declared. On a
 * Drupal 10+ platform whose site-local Drush is unlocked, the platform's typed
 * symfony/console is then the one they meet, and the task dies with
 * "DrushInputAdapter::getFirstArgument() must be compatible" before any hook
 * runs, so the lock every task asks for (provision_drush_local_lock_needed())
 * can never reach. Install moved to the Drush level for that reason; the other
 * site and platform tasks follow it here.
 *
 * Called from each command's own pre_validate hook, which Drush runs after it
 * has declared its adapters and before every validate hook of every engine
 * (Drupal, Backdrop, Grav, Textpattern, db, http), so all of them see the root
 * bootstrapped as they did at dispatch. The root Drush selected from the alias
 * is kept; d()->root fills it only when none was selected. Re-entry from an
 * in-process drush_invoke() (the safety backup of a Clone, Migrate or Restore)
 * finds the phase reached and does nothing; the safety backup of a Delete,
 * which runs before Delete bootstraps anything, bootstraps the root here, so
 * its Drupal 8+ lock test now runs there too.
 *
 * @return bool
 *   TRUE once the root is bootstrapped, FALSE with an error set otherwise.
 */
function provision_task_root_bootstrap() {
  if (drush_get_context('DRUSH_BOOTSTRAP_PHASE', -1) >= DRUSH_BOOTSTRAP_DRUPAL_ROOT) {
    return TRUE;
  }
  if (!drush_get_context('DRUSH_SELECTED_DRUPAL_ROOT') && !empty(d()->root)) {
    drush_set_context('DRUSH_SELECTED_DRUPAL_ROOT', d()->root);
  }
  if (drush_bootstrap(DRUSH_BOOTSTRAP_DRUPAL_ROOT)) {
    return TRUE;
  }
  $errors = drush_get_error_log();
  foreach ($errors as $type => &$error) {
    $error = "$type: {$error[0]}";
  }
  return drush_set_error('DRUSH_INVALID_DRUPAL_ROOT',
    dt('A codebase was not found in @path. The errors were: @errors', array(
      '@path' => (string) drush_get_context('DRUSH_SELECTED_DRUPAL_ROOT'),
      '@errors' => implode('|', $errors),
    )));
}

/**
 * Implements drush_hook_pre_validate() for provision-backup.
 */
function drush_provision_backup_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-restore.
 */
function drush_provision_restore_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-deploy.
 */
function drush_provision_deploy_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-migrate.
 */
function drush_provision_migrate_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-clone.
 */
function drush_provision_clone_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-import.
 */
function drush_provision_import_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-enable.
 */
function drush_provision_enable_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-disable.
 */
function drush_provision_disable_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * A platform recorded at its project folder, loaded at the docroot below it.
 *
 * The Add platform form records a Composer build whose Docroot field was left
 * empty at its project folder, and Verify finds the code in web/ (or
 * docroot/, html/) below it before it loads anything. Lock and Unlock loaded
 * the recorded folder as it is and failed. This finds the docroot the way
 * Verify does, for a platform's own task only; a root that holds index.php
 * is kept as it is.
 */
function provision_platform_task_root_found() {
  if (d()->type !== 'platform' || empty(d()->root)) {
    return;
  }
  $root = provision_auto_fix_platform_root(d()->root);
  if ($root !== d()->root) {
    d()->root = $root;
    drush_set_context('DRUSH_SELECTED_DRUPAL_ROOT', $root);
  }
}

/**
 * Implements drush_hook_pre_validate() for provision-lock.
 */
function drush_provision_lock_pre_validate() {
  provision_platform_task_root_found();
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-unlock.
 */
function drush_provision_unlock_pre_validate() {
  provision_platform_task_root_found();
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_pre_validate() for provision-login-reset.
 */
function drush_provision_login_reset_pre_validate() {
  return provision_task_root_bootstrap();
}

/**
 * Implements drush_hook_validate() for provision-delete.
 *
 * A platform whose tree another platform also serves is never deleted from
 * disk: the Delete removes its record alone. When sites still name it the
 * Delete is refused, --force included: the tree is the other platform's too.
 * The first hook of the command, so nothing has been touched when it refuses.
 */
function drush_provision_delete_validate() {
  if (d()->type !== 'platform') {
    return;
  }
  $twin = _provision_platform_twin();
  if ($twin === FALSE) {
    _provision_platform_keep_held_deploy_paths();
    return;
  }
  $sites = _provision_platform_named_by_sites(d()->name);
  if (!empty($sites)) {
    return drush_set_error('PROVISION_PLATFORM_SHARED_ROOT', dt('Platform @twin serves the same tree @root, and sites still name this platform (@sites): they must be deleted, or migrated to a platform on another path, before this platform can be deleted. The shared tree is not deleted.', array(
      '@twin' => $twin,
      '@root' => d()->root,
      '@sites' => implode(', ', $sites),
    )));
  }
  drush_log(dt('DELETE/SHARED @root also serves platform @twin: only this platform\'s record is removed, the tree stays', array(
    '@root' => d()->root,
    '@twin' => $twin,
  )), 'warning');
  // A Git or Composer deployed platform's post-delete hooks (hosting_git,
  // hosting_deploy) remove its repository or project path when it differs
  // from the root: here that path is the other platform's too. Unset for
  // this process only, as on a platform deployed by neither; the alias that
  // holds them is removed.
  foreach (array('repo_path', 'git_repository_path', 'composer_project_path', 'composer_git_path') as $property) {
    d()->$property = NULL;
  }
}

function _provision_default_web_group() {
  $info = posix_getgrgid(posix_getgid());
  $common_groups = array(
    'www-data',
    'apache',
    'nginx',
    'www',
    '_www',
    'webservd',
    'httpd',
    'nogroup',
    'nobody');
  // The caller's own primary group used to close the list. On BOA that group
  // is the account's per-instance group (named after the account itself), a
  // tenant-isolation group and never a web group: offering it would chgrp
  // settings.php away from the FPM pool's www-data on a box with no common
  // web group. Only a primary group that is not the caller's own name stays
  // a candidate.
  if (isset($info['name']) && $info['name'] != provision_current_user()) {
    $common_groups[] = $info['name'];
  }

  foreach ($common_groups as $group) {
    if (provision_posix_groupname($group)) {
      return $group;
      break;
    }
  }
  return NULL;
}

/**
 * determine the number of CPU on the machine
 *
 * This tries a best guess at the number of CPUs running on the system. This is
 * useful for calculating sane load threshold.
 *
 * On Linux, this parses /proc/cpuinfo and looks for lines like this:
 *
 * processor	: 0
 * ...
 * processor	: 1
 * processor	: n
 *
 * The number of CPUs on the system is n+1, we just count the number of lines.
 *
 * Other systems remain to be implemented, and would be best implemetend
 * through a PECL (or similar) extension that would use the POSIX sysconf
 * interface, as such:
 *
 * ncpus = sysconf(_SC_NPROCESSORS_ONLN);
 *
 * If no method can be found to figure out the number of CPUs, this will return
 * FALSE.
 *
 * People wishing to extend this to other platforms should look at
 * suggestions at:
 *
 * http://groups.google.com/group/sage-devel/browse_thread/thread/d65209f7ad6057fc
 *
 * @see provision_load_critical()
 * @todo implement for other systems than Linux
 */
function provision_count_cpus() {
  $ncpus = FALSE;
  if (is_readable("/data/all/cpuinfo")) {
    # this should work on BOA with a /data/all/cpuinfo generated daily
    $cpuinfo = (int) file_get_contents("/data/all/cpuinfo");
    if ($cpuinfo !== FALSE && is_numeric($cpuinfo)) {
      $ncpus = $cpuinfo;
    }
  }
  elseif (is_readable("/proc/cpuinfo")) {
    # this should work on Linux with a /proc filesystem
    $cpuinfo = file_get_contents("/proc/cpuinfo");
    if ($cpuinfo !== FALSE) {
      if (preg_match_all("/^processor.*:.*[0-9]+$/m", $cpuinfo, $matches)) {
        $ncpus = count(array_pop($matches));
      }
    }
  }
  return $ncpus;
}

define('CRITICAL_LOAD_MULTIPLIER', 5);
define('CRITICAL_LOAD_THRESHOLD', 10);
/**
 * Seconds a hostmaster-migrate waits at its start for a critical load to drop.
 */
define('PROVISION_PANEL_MOVE_WAIT', 600);
if (!defined('AEGIR_BACKUP_MODE_CTRL')) {
  // Scoped by uid: /tmp is shared and sticky, so an unscoped file written by
  // one Octopus account blocks (and silently mis-modes) every other account's
  // backups. Frontend and backend run as the same account user, so both
  // resolve the same path. posix_getuid() (real process uid), NOT getmyuid()
  // — the latter returns the entry-script file OWNER, which is root for the
  // shared drush8 launcher and would collapse every account onto one path.
  if (function_exists('posix_getuid')) {
    define('AEGIR_BACKUP_MODE_CTRL', '/tmp/aegir_backup_mode.' . (int) posix_getuid() . '.txt');
  }
  else {
    define('AEGIR_BACKUP_MODE_CTRL', '/tmp/aegir_backup_mode.' . (int) getmyuid() . '.txt');
  }
}

/**
 * Reduce a backup-mode ctrl-file payload to a known mode or FALSE.
 *
 * The ctrl file lives on world-writable /tmp, so its content is untrusted:
 * only the exact frontend-offered mode strings may steer tar/dump behaviour.
 */
function provision_backup_mode_sanitize($backup_mode) {
  $backup_mode = trim((string) $backup_mode);
  $known = array(
    'backup_mysqldump_only',
    'site_files_without_db_backup',
    'site_files_with_mysqldump',
  );
  return in_array($backup_mode, $known, TRUE) ? $backup_mode : FALSE;
}

/**
 * Resolve this process's backup mode exactly once.
 *
 * The first call latches the outcome in SELECTED_BACKUP_MODE - including the
 * FALSE "this process is modeless" verdict - and every later call returns the
 * latch. That is what makes an implicit (clone/migrate/delete/restore) backup
 * immune to a ctrl file appearing mid-flow: the per-hook copies of this block
 * used to gate the ctrl read on empty($backup_mode), and empty(FALSE) is TRUE,
 * so a modeless process re-read the ctrl file in every later hook and could
 * adopt a concurrent task's mode minutes into its own run.
 *
 * AEGIR_BACKUP_MODE_CTRL_READ is latched here iff the ctrl file content became
 * the operative mode; the backup validate consume keys on that provenance.
 *
 * Hostmaster flows never carry a mode and never touch the ctrl file: they get
 * FALSE without latching anything, so a concurrent task's live channel stays
 * intact and $backup_mode is a defined, falsy local in every caller.
 */
function provision_backup_mode_resolve() {
  if (defined('SELECTED_BACKUP_MODE')) {
    return SELECTED_BACKUP_MODE;
  }
  if (provision_is_hostmaster_site()) {
    return FALSE;
  }
  $backup_mode = provision_backup_mode_sanitize(drush_get_option('selected_backup_mode', FALSE));
  if (empty($backup_mode)) {
    // The control file carries a Backup task's mode from the queue to that
    // task's provision-backup, the only process the queue writes it for. Any
    // other process finds it there only beside such a task, or left behind by
    // one, and took that task's mode: a copying task's deploy then looked for
    // a dump its modeless safety copy never wrote, and failed. So the safety
    // copies made inside a task and every deploy never read it.
    if (!provision_task_is_top_level('provision-backup')) {
      if (file_exists(AEGIR_BACKUP_MODE_CTRL)) {
        drush_log(dt('BACKUP/MODE/SKIP the backup mode control file belongs to a Backup task of its own; this process does not read it.'), 'info');
      }
    }
    elseif (file_exists(AEGIR_BACKUP_MODE_CTRL)) {
      $backup_mode = provision_backup_mode_sanitize(@file_get_contents(AEGIR_BACKUP_MODE_CTRL));
      if ($backup_mode) {
        define('AEGIR_BACKUP_MODE_CTRL_READ', TRUE);
        drush_log(dt("BACKUP/MODE/SET from control file: @var", array('@var' => $backup_mode)), 'success');
      }
    }
    else {
      drush_log("Backup mode control file not found.", 'info');
    }
  }
  define('SELECTED_BACKUP_MODE', $backup_mode);
  if ($backup_mode) {
    drush_set_option('backup_mode', $backup_mode);
  }
  return $backup_mode;
}

/**
 * determine if overall load of the machine is critical
 *
 * We use the "average system load" of the system as a metric, as available
 * through 'uptime' or in PHP sys_getloadavg() since 5.1. The load is usually
 * defined as "the number of processes in the system run queue"
 *
 * It's not a really reliable metric, but it's the best shot we've got without
 * getting into real specific details about I/O, CPU or memory load that are
 * going to be even tougher to evaluate.
 *
 * We base our evaluation on the number of CPUs on the servers. If there are
 * more than 5 processes waiting per CPU, we abort completely. If we ignore the
 * number of available CPUs, we assume a critical limit is a load of 10.
 *
 * @see sys_getloadavg()
 */
function provision_load_critical($load = NULL, $threshold = NULL) {
  if (is_null($load)) {
    $load = sys_getloadavg();
  }
  if (is_null($threshold)) {
    if ($ncpus = provision_count_cpus()) {
      $threshold = $ncpus * drush_get_option('critical_load_multiplier', CRITICAL_LOAD_MULTIPLIER);
    }
    else {
      // can't determine the number of CPU, we hardcode at load 10
      $threshold = drush_get_option('critical_load_threshold', CRITICAL_LOAD_THRESHOLD);
    }
  }
  return ($load[0] > $threshold);
}

/**
 * Check whether a Hosting feature is enabled.
 */
function provision_hosting_feature_enabled($feature) {
  $features = drush_get_option('hosting_features', array());
  return array_key_exists($feature, $features) && $features[$feature];
}

/**
 * Generate one-time login link
 *
 * Returns an empty string when the user-login child printed no reset URL: a
 * failed or silent child returns FALSE or stray output, never a link.
 */
function provision_generate_login_reset() {
  $uri = d()->redirection ?: d()->uri;
  // A subdirectory address (example.com/site1) carries its parent's host, and
  // a bootstrap under it keys the site's cache on the parent's name: it reads
  // and writes the parent site's cache entries. Bootstrap under the site's own
  // name, then point the link at the subdirectory address.
  $subdir = is_string($uri) && strpos($uri, '/') !== FALSE;
  $result = drush_invoke_process(d()->name, 'user-login', array(), array('uri' => $subdir ? d()->uri : $uri, 'no-browser' => TRUE));
  $output = (is_array($result) && isset($result['output'])) ? (string) $result['output'] : '';
  $link = '';
  // The child prints the URL with a trailing newline, which must not reach
  // the panel's redirect.
  foreach (explode("\n", $output) as $line) {
    $line = trim($line);
    if ($line !== '' && strpos($line, '/user/reset/') !== FALSE) {
      $link = $line;
      break;
    }
  }
  if ($link !== '' && $subdir) {
    $link = str_replace('://' . d()->uri . '/', '://' . $uri . '/', $link);
  }

  return $link;
}

/**
 * Task log line for a generated one-time login link.
 *
 * The link stays out of the log, which every login allowed to read the site's
 * tasks can see; the line names where the panel offers it instead.
 */
function provision_login_link_message() {
  return dt('One-time login link generated: use the "Log in to" link at the top of the site page in the control panel. It works once, within 24 hours.');
}
