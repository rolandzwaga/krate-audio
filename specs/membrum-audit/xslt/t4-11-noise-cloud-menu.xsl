<?xml version="1.0" encoding="UTF-8"?>
<!--
  t4-11-noise-cloud-menu.xsl - the Advanced Source section gains the Noise Cloud menu (fix plan T4.11, MB-213; user
  ruling 2026-11-25 (C): NoiseBody's mode cloud is a per-pad parameter with an editor control, as Kettle in T4.7).
  Identity transform plus:

    1. A control tag "NoiseCloud" = 329 (kNoiseCloudId, plugin_ids.h), after BodyTrim.
    2. In SelectedPadAdvanced, right under the Body label and menu (172 / 216, 182) and right of the Press knob (ends
       at x 170), a "Cloud" label at 172, 214 and a COptionMenu (Sparse / Dense) at 216, 212, the Body menu's size
       and style. Both sit inside the Source fieldset (4..392 x 166..262); no other view moves.

  Apply:  npx xslt3 -xsl:specs/membrum-audit/xslt/t4-11-noise-cloud-menu.xsl
                    -s:plugins/membrum/resources/editor.uidesc -o:OUT
  No strip-space and no indent: whitespace text nodes are copied, so only the three new elements are new. Then
  restore the file's own formatting on OUT (line ends, the attribute layout of the elements the serializer
  rewrote): the inserted lines are the only change to keep.
-->
<xsl:stylesheet version="3.0"
                xmlns:xsl="http://www.w3.org/1999/XSL/Transform">

  <xsl:output method="xml" encoding="UTF-8" indent="no"/>
  <xsl:mode on-no-match="shallow-copy"/>

  <!-- 1. control tag -->
  <xsl:template match="control-tags/control-tag[@name = 'BodyTrim']">
    <xsl:copy-of select="."/>
    <xsl:text>&#10;    </xsl:text>
    <control-tag name="NoiseCloud" tag="329"/>
  </xsl:template>

  <!-- 2. the Cloud label and menu after the Advanced template's Body menu -->
  <xsl:template match="template[@name = 'SelectedPadAdvanced']//view[@control-tag = 'BodyModel']
                         [@origin = '216, 182']">
    <xsl:copy-of select="."/>
    <xsl:text>&#10;        </xsl:text>
    <view class="CTextLabel" title="Cloud" origin="172, 214" size="40, 14" font="label-font" font-color="text-primary" transparent="true" horizontal-alignment="left"/>
    <xsl:text>&#10;        </xsl:text>
    <view class="COptionMenu" control-tag="NoiseCloud" origin="216, 212" size="100, 20" font="label-font" font-color="text-primary" frame-color="accent" back-color="bg-panel" fill-color="bg-panel" frame-width="1" transparent="false" style-3D-in="false" style-3D-out="false"/>
  </xsl:template>

</xsl:stylesheet>
