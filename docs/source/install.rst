Installation
=============

c104 is a compiled module. Ready-made packages (wheels) exist for the usual systems, so no compiler is needed there.

.. code-block:: bash

   python3 -m pip install c104

The module itself needs no other package. Configuration files (:ref:`c104.Config`) are read with PyYAML, which
comes along with ``python3 -m pip install "c104[yaml]"``.

Check the result:

.. code-block:: bash

   python3 -m pip show c104
   python3 -c "import c104; print(c104.Server)"

What is supported
-----------------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Item
     - Supported
   * - Python
     - CPython 3.9 to 3.15, also the free-threaded builds 3.14t and 3.15t; 3.13t is built from the source package
   * - Linux
     - x86-64 and ARM 64 bit with glibc (manylinux); not Alpine (musl)
   * - Windows
     - x86-64
   * - macOS
     - Intel and Apple silicon

On another system ``pip`` builds the module from its source package. This needs a C++ compiler for C++20, ``pip`` fetches CMake;
see the next section.

A virtual environment keeps the installation apart from the system:

.. code-block:: bash

   python3 -m venv venv
   . venv/bin/activate        # Windows: venv\Scripts\activate
   python3 -m pip install c104

Build from the sources
----------------------

.. code-block:: bash

   git clone --depth=1 --branch=main https://github.com/Fraunhofer-FIT-DIEN/iec104-python.git
   cd iec104-python
   git submodule update --init
   python3 -m pip install .

The submodules (lib60870, mbedtls, pybind11) are required; without them the build fails. On Windows the build needs
the Visual Studio 2022 Build Tools.

The current development version installs directly from the repository:

.. code-block:: bash

   python3 -m pip install c104@git+https://github.com/Fraunhofer-FIT-DIEN/iec104-python.git

Coming from version 2
---------------------

Version 3 changes parts of the API. :doc:`migrate_v3` lists the changes that can affect your code with the replacement;
``add_point(type=...)`` still works and warns with ``DeprecationWarning``.

Next
----

:doc:`tutorials/first_steps` builds the first server and client. If something fails: :doc:`troubleshooting`.
