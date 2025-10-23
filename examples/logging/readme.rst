Logging example
===============

This sample demonstrates how Cyclone DDS applications can emit diagnostic
messages by using the logging macros that are part of the public C API.  The
program can run either as a publisher or a subscriber and writes informative
log lines for each significant event (entity creation, discovery and the
transmission or reception of samples).  The messages appear on the default log
sink which is shared with the rest of Cyclone DDS — by default this means the
console and the ``cyclonedds.log`` file in the working directory.

Building the example
--------------------

The example follows the same build steps as the other C samples:

.. code-block:: bash

   cmake -S . -B build -DBUILD_EXAMPLES=ON
   cmake --build build --target logging

Running the example
-------------------

Start the subscriber in one terminal:

.. code-block:: bash

   ./build/bin/logging --subscriber

The process will stay alive, logging that it is waiting for a publisher.  Start
the publisher from another terminal (or the same one in the background) to see
how log lines are generated for each published sample:

.. code-block:: bash

   ./build/bin/logging --publisher --samples 3

Both sides write informational records when a peer is matched and whenever a
sample is exchanged.  Adjust ``--samples`` or ``--domain`` to exercise logging
across different domains or with a different workload.
