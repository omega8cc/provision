<?php
/**
 *  @file
 *    Rebuild all the caches
 */

cache_clear_all('*', 'cache_form', TRUE);
try {
  drupal_flush_all_caches();
}
catch (PDOException $e) {
  // This also writes what is new in the code into the site's {system} table.
  // Another process of the site that did so at the same moment was first with
  // a row: the table is complete now, and a second run finds it so.
  drupal_flush_all_caches();
}
drush_log(dt('All caches flushed'));
