/* Reads the logs of both plugins continuously and hands them to the diagnosis. */
#pragma once

/* Reads what the plugins wrote since the Vita booted (blocking, less than a second), then follows the
 * rest in a separate thread. Call it before creating the network. */
void journaux_debut(void);
