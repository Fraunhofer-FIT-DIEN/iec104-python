TLS
###

IEC 60870-5-104 itself has no protection: whoever reaches port 2404 can read every value and send every command.
TLS (IEC 62351-3) adds three things: nobody can read along, nobody can change a message on its way, and each side
knows who the other one is. In c104 a ``c104.TransportSecurity`` object holds the settings; a server or a client
gets it at creation:

.. code-block:: python

   server = c104.Server(ip="0.0.0.0", port=19998, transport_security=tls)
   client = c104.Client(transport_security=tls)

The script ``examples/tutorials/tls_steps.py`` tightens the settings in four steps. Every step starts a server and a
client on ``127.0.0.1:2404``, the client reads one value, and the script prints whether that worked. The usual port
for IEC 60870-5-104 with TLS is 19998.

The certificates
----------------

A certificate says "this public key belongs to this name" and is signed by a certificate authority (CA). Each side
needs three files:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - File
     - Purpose
   * - own certificate (``server1.crt``)
     - shown to the partner: who am I
   * - own private key (``server1.key``)
     - proves that the certificate is mine; never leaves the device
   * - certificate of the authority (``ca.crt``)
     - whom do I trust: certificates signed by this authority

In c104 **both** sides show a certificate: a server refuses a client without one.

The tutorial uses test certificates: one authority, two servers (``server1``, ``server2``) and two clients
(``client1``, ``client2``). ``bin/gen-certs.sh`` of the repository creates them in ``tests/certs`` with OpenSSL:

.. code-block:: bash

   bin/gen-certs.sh

For one certificate the script does this:

.. code-block:: bash

   # the authority: a key and a certificate signed with this key
   openssl genrsa -out ca.key 4096
   openssl req -x509 -new -nodes -key ca.key -sha256 -subj '/CN=Local Test Certificate Authority' -days 3650 -out ca.crt

   # a server: a key, a request with the name of the server, and the certificate signed by the authority
   openssl genrsa -out server1.key 4096
   openssl req -new -key server1.key -out server1.csr -subj '/CN=Local Test Server 1'
   openssl x509 -req -in server1.csr -CA ca.crt -CAkey ca.key -CAcreateserial -out server1.crt -sha256 -days 3650

.. warning::

   These certificates are for tests. In a plant the operator's certificate authority issues the certificates, the
   private keys are created on the devices and protected there, and ``ca.key`` is kept away from every device.

Step 1: encrypt and validate
----------------------------

**Goal:** an encrypted connection between partners that hold a certificate of the same authority.

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: step_1_server

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: step_1_client

.. code-block:: text

   --- step 1: encrypted, both sides with a certificate of the same authority
   client 1: connected, voltage 230.5 V
   a client without TLS: NO CONNECTION
   SV  TLS event 8: Alarm: handshake failed for unknown reason

``validate=True`` checks the certificate of the partner against the authority, including the validity period. The
second line shows a client without ``transport_security``: the server does not talk to it.

Three properties of ``c104.TransportSecurity``:

* Once a server or a client has it, it cannot be changed any more.
* Several servers may share one object, or several clients, but not a server and a client.
* The private key may be encrypted: ``set_certificate(cert=..., key=..., passphrase=...)``.

What step 1 does **not** give: every holder of a certificate of this authority is accepted, a meter as well as a
control station. Steps 2 and 3 narrow that down.

Step 2: the client checks the name of the server
------------------------------------------------

**Goal:** the client talks to one server only, and the program learns why a connection fails.

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: step_2_client

The name is compared with the subject alternative names of the certificate; the common name (CN) counts only if the
certificate has none. The certificate of the test server carries only the common name ``Local Test Server 1``; a real
one carries the host name.

A failed handshake only shows as a connection that does not open. ``TransportSecurity.on_event`` tells the reason:

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: Events.on_event

.. code-block:: python

   events = Events("CL")
   tls.on_event(callable=events.on_event)

.. code-block:: text

   --- step 2: the client checks the name of the server
   expected name 'Local Test Server 1': connected, voltage 230.5 V
   expected name 'rtu7.example.com': NO CONNECTION
   SV  TLS event 8: Alarm: handshake failed for unknown reason
   CL  TLS event 6: Alarm: Certificate verification failed
   CL  TLS event 31: Alarm: Certificate validation: Certificate Common Name (CN) does not match with the expected hostname

The side that refuses knows the reason (event 31 on the client); the other side only sees that the handshake failed.
Look at the events of both sides when a connection does not come up.

The callback gets a level (``c104.TlsEventLevel.INFO``, ``WARNING``, ``INCIDENT``), a code, a text and the address of
the partner. It reports only: it cannot change the decision. It runs in a thread of c104; a client that cannot
connect tries again every second, so the same event arrives again and again.

Step 3: only known partners
---------------------------

**Goal:** the server accepts one client, the client one server, no matter what else the authority has signed.

With ``only_known=True`` the certificate of the partner must be in a list. Each side gets the certificate of the
other one (the ``.crt`` file, never the key):

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: step_3_server

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: step_3_client

.. code-block:: text

   --- step 3: only known partners
   client 1: connected, voltage 230.5 V
   client 2: NO CONNECTION
   SV  TLS event 8: Alarm: handshake failed for unknown reason
   SV  TLS event 13: Alarm: certificate validation: trusted individual certificate not available
   CL  TLS event 8: Alarm: handshake failed for unknown reason

Client 2 holds a valid certificate of the same authority and is refused all the same: it is not on the list of the
server.

.. list-table::
   :header-rows: 1
   :widths: 22 22 56

   * - ``validate``
     - ``only_known``
     - Accepted partners
   * - ``True``
     - ``True``
     - a certificate of the authority **and** on the list (step 3)
   * - ``True``
     - ``False``
     - every certificate of the authority (step 1); a client should add ``set_hostname_verification`` (step 2)
   * - ``False``
     - ``True``
     - a certificate on the list; authority and validity period are not checked
   * - ``False``
     - ``False``
     - in effect **everybody**: whoever sends the certificate of its own authority along is accepted. Encrypted, but
       nobody is authenticated. Do not use it

Step 4: TLS version and cipher suites
-------------------------------------

**Goal:** no connection with an old TLS version or a weak cipher suite.

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: step_4_harden

.. code-block:: text

   --- step 4: TLS 1.3 only
   client with TLS 1.3: connected, voltage 230.5 V
   client with TLS 1.2 at most: NO CONNECTION
   SV  TLS event 2: Alarm: Unsecure communication
   CL  TLS event 8: Alarm: handshake failed for unknown reason

Without ``set_version`` TLS 1.2 and TLS 1.3 are accepted, older versions never. The cipher suites must fit the
versions: a list with suites for TLS 1.3 only and a partner that speaks TLS 1.2 only never meet. Whether a partner
can do TLS 1.3 at all is a question for its manufacturer; many devices in the field speak TLS 1.2.

Two more settings concern long-lived connections: ``set_renegotiation_time`` (new keys after an interval, TLS 1.2)
and ``set_resumption_interval`` (how long a session may be resumed after a reconnect).

The whole script
----------------

Every line of the output is one call of ``attempt``, which starts a server and a client with the two configurations:

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: main

.. literalinclude:: ../../../examples/tutorials/tls_steps.py
   :pyobject: attempt

More:

* all settings: :doc:`../python/transportsecurity`, :doc:`../python/enum/tlsversion`, :doc:`../python/enum/tlscipher`
* ``examples/tls_server.py`` and ``examples/tls_client.py`` are a server and a client as two programs.
* TLS protects the connection, not the plant: a partner that is allowed to connect may still send every command.
  The server decides in ``Point.on_receive`` (:doc:`commands`), or a proxy in front of it does (:doc:`proxy`).

Next: :doc:`proxy`.
