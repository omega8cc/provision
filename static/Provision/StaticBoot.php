<?php
/**
 * @file
 * Minimal Drush 8 bootstrap class for static copies platforms.
 *
 * Exists ONLY to satisfy the bootstrap-phase gate: provision task commands
 * declare DRUSH_BOOTSTRAP_DRUPAL_ROOT/SITE, and without a candidate whose
 * valid_root() accepts a static copies root, drush refuses to dispatch them at all
 * ("needs a higher bootstrap level"). Registered via
 * hook_bootstrap_candidates() from the provision_static commandfile -- the
 * BackdropBoot/TxpBoot pattern, zero changes in the drush fork itself.
 *
 * The phases deliberately do ALMOST NOTHING: a static copy has no code to
 * bootstrap. The root phase loads the platform-level drushrc and pins the
 * root context, the site phase loads the site-level drushrc
 * (sites/<uri>/drushrc.php, the site options Provision writes). Every phase
 * above SITE is intentionally absent: a command asking for CONFIGURATION+ on
 * a static copies root fails the phase gate loudly, which is correct.
 *
 * Parse-conservative on purpose: bootstrap candidates are
 * probed on every box the shared provision tree ships to.
 */

class Provision_StaticBoot extends \Drush\Boot\BaseBoot {

  function valid_root($path) {
    if (!function_exists('provision_platform_is_static')) {
      return FALSE;
    }
    return provision_platform_is_static($path);
  }

  function get_version($root) {
    return '1';
  }

  function bootstrap_phases() {
    return array(
      DRUSH_BOOTSTRAP_DRUSH => '_drush_bootstrap_drush',
      DRUSH_BOOTSTRAP_DRUPAL_ROOT => 'bootstrap_static_root',
      DRUSH_BOOTSTRAP_DRUPAL_SITE => 'bootstrap_static_site',
    );
  }

  function bootstrap_init_phases() {
    return array(DRUSH_BOOTSTRAP_DRUSH);
  }

  /**
   * No phase contributes commandfile search paths: a static copy (fetched content,
   * served files included) must never be scanned for drush commandfiles.
   */
  function commandfile_searchpaths($phase, $phase_max = FALSE) {
    return array();
  }

  function command_defaults() {
    return array(
      'bootstrap' => DRUSH_BOOTSTRAP_DRUSH,
    );
  }

  function bootstrap_static_root_validate() {
    $root = drush_get_context('DRUSH_SELECTED_DRUPAL_ROOT');
    if (!$root) {
      $root = drush_get_option('root');
    }
    if (!$root || !$this->valid_root($root)) {
      return drush_bootstrap_error('DRUSH_INVALID_DRUPAL_ROOT',
        dt('The path !root is not a valid static copies root.', array('!root' => (string) $root)));
    }
    drush_bootstrap_value('drupal_root', $root);
    return TRUE;
  }

  function bootstrap_static_root() {
    // Platform-level drushrc (sites/all/drush/drushrc.php -- the CMS-agnostic
    // Drushrc config the platform verify renders).
    drush_load_config('drupal');
    $root = drush_set_context('DRUSH_DRUPAL_ROOT', drush_bootstrap_value('drupal_root'));
    chdir($root);
    if (!defined('DRUSH_DRUPAL_CORE')) {
      define('DRUSH_DRUPAL_CORE', $root);
    }
    drush_set_context('DRUSH_DRUPAL_CORE', $root);
    _drush_preflight_global_options();
  }

  function bootstrap_static_site_validate() {
    $uri = drush_get_context('DRUSH_SELECTED_URI');
    if (!$uri) {
      $uri = drush_get_option('uri');
    }
    if ($uri) {
      drush_bootstrap_value('site', $uri);
    }
    return TRUE;
  }

  function bootstrap_static_site() {
    // Site-level drushrc (sites/<uri>/drushrc.php -- the BOA option carrier).
    drush_load_config('site');
    $uri = drush_bootstrap_value('site');
    if ($uri) {
      drush_set_context('DRUSH_URI', $uri);
    }
  }
}
